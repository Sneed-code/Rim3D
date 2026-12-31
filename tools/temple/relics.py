"""What stands in the great temple's rooms, and its gates, seals and doors. Pieces named without GT_ are things of the game (Things/Sites.json)."""
import math

import numpy as np

import halls
from halls import lying, pointing
from order import ORDER, base, cornice, cyma, leaf, niche_hole, panel, slab, sweep, torus
from shapes import Kit, turn


def outlined(k, m, s, poly, depth, slot, face=(0, -1, 0)):
    """A flat shape standing depth out of the plane y = 0, its rim taken off."""
    q = Kit("cut", s)
    P = np.array(poly, float)
    c = P.mean(0)
    n = [(p + (c - p) / (np.linalg.norm(c - p) + 1e-9) * min(.008, depth)) for p in P]
    q.grid([[(x, 0, z) for x, z in P], [(x, -depth + .004, z) for x, z in P], [(x, -depth, z) for x, z in n]], slot, close_u=True)
    q.poly([(x, -depth, z) for x, z in n], slot, face)
    k.join(q, m)


def eye_shape(w, h, n=24):
    t = np.linspace(-1, 1, n)
    return [(w * u, -h * math.cos(u * math.pi / 2) ** .85) for u in t] + [(w * u, h * math.cos(u * math.pi / 2) ** .85) for u in t[::-1][1:-1]]


def great_eye(k, m, r, slot="GT_Bronze", iris="GT_Gold"):
    """The sign of the place: lids, a turned iris, rays."""
    q = Kit("great eye", r)
    o = np.array(eye_shape(r, r * .52))
    i_ = np.array(eye_shape(r * .86, r * .40))
    rows = [[(x, 0, z) for x, z in o], [(x, -.10 * r, z) for x, z in o * .985], [(x, -.12 * r, z) for x, z in (o * .6 + i_ * .4)], [(x, -.09 * r, z) for x, z in i_], [(x, -.02 * r, z) for x, z in i_ * .99]]
    q.grid(rows, slot, close_u=True)
    q.poly([(x, -.02 * r, z) for x, z in i_ * .99], slot, (0, -1, 0))
    d = Kit("iris", r)
    d.lathe([(.36 * r, .02 * r), (.36 * r, .10 * r), (.33 * r, .13 * r), (.29 * r, .13 * r), (.27 * r, .09 * r)], slot, 48)
    d.lathe([(.27 * r, .09 * r), (.15 * r, .11 * r)], iris, 144, wobble=lambda t, z, a: a * (1 + .03 * math.cos(36 * t)))
    d.lathe([(.15 * r, .11 * r), (.14 * r, .14 * r), (.10 * r, .17 * r), (.001, .18 * r)], "GT_Dark", 32)
    q.join(d, lying())
    k.join(q, m)


# ---- in the tombs -----------------------------------------------------------------------------------------------------------------------------
def chest(k, L=2.3, w=1.15, h=.86):
    """A stone chest for one, its long sides carved with a wreath held by rings; x along it."""
    k.box(-L / 2 - .05, -w / 2 - .05, 0, L / 2 + .05, w / 2 + .05, .14, "GT_Dark", .02, "b")
    for side in range(4):
        long = side % 2 == 0
        a, b = (L / 2, w / 2) if long else (w / 2, L / 2)
        q = Kit("side", side)
        q.run([(.03, .14), (.05, .17), (.05, .20), *cyma(.045, .21, .0, .27), (0, .28)], -a - .03, a + .03, "GT_Pale", 4, False)
        q.grid([[(x, 0, z) for x in np.linspace(-a, a, 9)] for z in (.27, h - .10)], "GT_Pale")
        q.run([(0, h - .12), *cyma(.004, h - .11, .05, h - .04), (.055, h), (-.10, h)], -a - .05, a + .05, "GT_Pale", 4, False)
        n = 3 if long else 1
        for i in range(n):  # wreaths hung in bows
            c, half = -a + (2 * a) * (i + .5) / n, a / n * .84
            pts = [(c + half * t, -.03 - .02 * (1 - t * t), h - .22 - .22 * (1 - t * t)) for t in np.linspace(-1, 1, 26)]
            g = Kit("wreath", i)
            g.tube(pts, [.016 + .030 * math.sqrt(max(0, 1 - (2 * j / 25 - 1) ** 2)) * (1 + .16 * math.sin(j * 2.1)) for j in range(26)], "GT_Pale", 9)
            q.join(g)
            for t in np.linspace(-.8, .8, 9):  # leaves standing off it
                p = (c + half * t, -.055, h - .22 - .22 * (1 - t * t))
                leaf(q, .12, .07, 0, .02, .02, "GT_Pale", np.array([[1, 0, 0, p[0]], [0, 1, 0, p[1]], [0, 0, 1, p[2] - .02], [0, 0, 0, 1]], float) @ turn(0))
            if long:
                great_eye(q, np.array([[1, 0, 0, c], [0, 1, 0, 0], [0, 0, 1, h - .27], [0, 0, 0, 1]], float), .15, "GT_Pale", "GT_Red")
        for x in ([-a + .03, *[-a + 2 * a * i / n for i in range(1, n)], a - .03]):
            t = Kit("ring", int(x * 100))
            t.tube([(x + .035 * math.cos(u), -.03, h - .20 + .035 * math.sin(u)) for u in np.linspace(0, 2 * math.pi, 17)], .010, "GT_Pale", 7)
            q.join(t)
        k.join(q, turn(90 * side) @ turn(0, 0, -b, 0))


def lid(k, m, L=2.3, w=1.15):
    """Like a little roof, with ears at its corners."""
    q = Kit("lid")
    a, b = L / 2 + .06, w / 2 + .06
    q.box(-a, -b, 0, a, b, .10, "GT_Pale", .02, "t")
    sh = q.shift()
    H = .34
    for s in (-1, 1):
        rows = []
        for i in range(12):  # tiles in rows
            t0 = i / 12
            rows.append([(x, s * b * (1 - t0), .10 + (H - .10) * t0) for x in np.linspace(-a, a, 41)])
            rows.append([(x, s * b * (1 - t0 - .078), .10 + (H - .10) * (t0 + .078) + .012 + .006 * math.cos(j * math.pi)) for j, x in enumerate(np.linspace(-a, a, 41))])
        rows.append([(x, 0, H) for x in np.linspace(-a, a, 41)])
        q.grid(rows, "GT_Pale", flip=s > 0, shift=sh)
    q.tube([(x, 0, H - .005) for x in np.linspace(-a, a, 9)], .035, "GT_Pale", 10)
    for s in (-1, 1):
        q.poly([(s * a, -b, .10), (s * a, b, .10), (s * a, 0, H)], "GT_Pale", (s, 0, 0))
        great_eye(q, turn(90 * s, s * a, 0, .19), .11, "GT_Pale", "GT_Red")
        for u in (-1, 1):
            e = Kit("ear", s * 2 + u)
            e.lathe([(.15, 0), (.15, .02), (.13, .10), (.08, .18), (.001, .22)], "GT_Pale", 14, arc=(0, 2 * math.pi))
            q.join(e, turn(0, s * (a - .11), u * (b - .11), .08))
    k.join(q, m)


def sarcophagus():
    k = Kit("GT_Sarcophagus")
    chest(k), lid(k, turn(0, 0, 0, .86))
    return k


def sarcophagus_open():
    """The lid was levered off and stands against the side. Somebody took their time."""
    k = Kit("GT_SarcophagusOpen")
    chest(k)
    L, w, h, t = 2.3, 1.15, .86, .13
    x, y = L / 2 - t, w / 2 - t
    z0 = .24
    for q, n in ((((-x, -y, z0), (x, -y, z0), (x, -y, h), (-x, -y, h)), (0, 1, 0)), (((-x, y, z0), (x, y, z0), (x, y, h), (-x, y, h)), (0, -1, 0)), (((-x, -y, z0), (-x, y, z0), (-x, y, h), (-x, -y, h)), (1, 0, 0)),
                 (((x, -y, z0), (x, y, z0), (x, y, h), (x, -y, h)), (-1, 0, 0)), (((-x, -y, z0), (x, -y, z0), (x, y, z0), (-x, y, z0)), (0, 0, 1))):
        k.poly(q, "GT_Rough", n)
    for a in ((-L / 2, -w / 2, L / 2, -y), (-L / 2, y, L / 2, w / 2), (-L / 2, -y, -x, y), (x, -y, L / 2, y)):
        k.poly([(a[0], a[1], h - .001), (a[2], a[1], h - .001), (a[2], a[3], h - .001), (a[0], a[3], h - .001)], "GT_Pale", (0, 0, 1))
    halls.wrapped(k, 1.75, turn(180, .88, 0, z0 + .01), 5)
    a = math.radians(66)
    c, s = math.cos(a), math.sin(a)
    lid(k, np.array([[1, 0, 0, .18], [0, c, -s, .98], [0, s, c, .62], [0, 0, 0, 1]], float) @ np.diag([1, 1, 1, 1.0]))
    for i in range(9):
        q = Kit("chip", i)
        r = k.rng.uniform(.02, .07)
        q.box(-r, -r * .8, 0, r, r * .8, r * .9, "GT_Pale", r * .3, "b")
        k.join(q, turn(k.rng.uniform(0, 90), k.rng.uniform(-1.2, 1.2), -w / 2 - k.rng.uniform(.10, .35), 0))
    return k


def jar(k, x, y, h, lean=0.0, yaw=0.0, slot="GT_Clay", seed=0, shut=True):
    q = Kit("jar", seed)
    r = h * .27
    prof = [(.001, 0), (r * .35, .004), (r * .40, .02), (r * .42, .04 * h), (r * .78, .22 * h), (r, .48 * h), (r * .97, .62 * h), (r * .72, .76 * h), (r * .40, .83 * h), (r * .34, .90 * h), (r * .36, .955 * h), (r * .50, .965 * h), (r * .52, .985 * h), (r * .48, h), (r * .36, h)]
    q.lathe(prof, slot, 32, wobble=lambda t, z, a: a * (1 + .006 * math.sin(3 * t + seed) + .004 * math.sin(z * 170)))
    if shut:
        q.lathe([(r * .37, h - .02), (r * .40, h + .012), (r * .30, h + .03), (.001, h + .034)], "GT_Rough", 20)
    else:
        q.lathe([(r * .36, h), (r * .32, h - .03), (r * .30, .84 * h), (.001, .80 * h)], "GT_Coal", 20)
    for s in (-1, 1):
        pts = [(s * (r * .36 + (r * .62) * math.sin(math.pi * t) ** .8 * (1 - .2 * t) + r * .42 * t), 0, h * (.93 - .22 * t)) for t in np.linspace(0, 1, 14)]
        q.tube(pts, .016 * h / .8, slot, 7)
    for z in (.50, .56):
        q.lathe([(r * 1.004, z * h), (r * 1.02, z * h + .008), (r * 1.0, z * h + .018)], "GT_Dark", 32)
    c, s = math.cos(lean), math.sin(lean)
    k.join(q, turn(yaw, x, y, 0) @ np.array([[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 0], [0, 0, 0, 1]], float))


def jars(letter):
    k = Kit("GT_Jars_" + letter)
    if letter == "A":
        for i, (x, y, h) in enumerate(((0, .05, 1.22), (-.50, .22, 1.05), (.44, .30, 1.10), (-.28, -.42, .82), (.36, -.34, .74), (.02, .62, .98))):
            jar(k, x, y, h, 0, 60 * i + 15, "GT_Clay" if i % 3 else "GT_Rough", i, i != 3)
    else:  # one rolled over and broke; a wooden chest gone grey, its lid up
        jar(k, -.42, .30, 1.16, 0, 20, "GT_Clay", 1), jar(k, .10, .52, .92, 0, 70, "GT_Rough", 2)
        q = Kit("lying")
        jar(q, 0, 0, .95, 0, 0, "GT_Clay", 3, False)
        k.join(q, pointing((-.55, -.42, .235), (.98, -.16, .02)))
        halls_box = Kit("box")
        halls_box.box(-.42, -.26, 0, .42, .26, .40, "GT_Bronze", .02, "bt")
        for x in (-.40, -.13, .13, .40):
            halls_box.box(x - .025, -.275, .0, x + .025, .275, .41, "GT_Gold", .008, "bt")
        halls_box.grid([[(x, .27 + .02 * 0 - .50 * math.sin(t) * .06 + .02, .40 + .50 * t) for x in np.linspace(-.42, .42, 5)] for t in np.linspace(0, 1, 5)], "GT_Bronze", flip=True)
        halls_box.grid([[(x, .27 + .035, .40 + .50 * t) for x in np.linspace(-.42, .42, 5)] for t in np.linspace(0, 1, 5)], "GT_Bronze")
        halls_box.poly([(-.40, -.24, .30), (.40, -.24, .30), (.40, .24, .30), (-.40, .24, .30)], "GT_Dirt", (0, 0, 1))
        for i in range(26):
            c = Kit("coin", i)
            c.lathe([(.017, 0), (.018, .002), (.017, .004), (.001, .004)], "GT_Gold", 12)
            k_ = turn(k.rng.uniform(0, 90), k.rng.uniform(-.34, .34), k.rng.uniform(-.2, .2), .301)
            halls_box.join(c, k_)
        k.join(halls_box, turn(24, .42, -.22, 0))
        for i in range(7):
            s = Kit("shard", i)
            a = k.rng.uniform(0, 6)
            s.lathe([(.20, 0), (.215, .07), (.21, .13)], "GT_Clay", 6, arc=(a, a + .6))
            s.lathe([(.195, .13), (.20, .07), (.185, 0)], "GT_Clay", 6, arc=(a, a + .6))
            k.join(s, turn(k.rng.uniform(0, 360), k.rng.uniform(-.1, .4), k.rng.uniform(-.75, -.45), 0))
    return k


def desk():
    k = Kit("GT_Desk")
    for s in (-1, 1):
        q = Kit("foot", s)
        q.run([(.30, 0), (.30, .10), (.26, .13), *cyma(.25, .15, .19, .30), (.19, .60), *cyma(.19, .62, .30, .80), (.31, .86), (-.31, .86)], -.09, .09, "GT_Pale", 1)
        q2 = Kit("foot2", s)
        q2.join(q), q2.join(q, turn(180))
        k.join(q2, turn(0, s * .62, 0, 0))
    k.box(-.92, -.42, .86, .92, .42, .97, "GT_Dark", .02, "")
    for i, (x, y, yw) in enumerate(((-.5, -.05, 8), (.12, .04, -5))):  # a tablet somebody was still writing on
        t = Kit("tab", i)
        t.box(-.17, -.23, 0, .17, .23, .035, "GT_Rough", .012, "b")
        for r in range(8):
            t.box(-.13, -.185 + .05 * r, .033, .13 - .1 * k.rng.random(), -.178 + .05 * r, .0365, "GT_Dark", .001, "b")
        k.join(t, turn(yw, x, y, .97))
    for i in range(4):
        r = Kit("roll", i)
        r.lathe([(.001, 0), (.030, 0), (.034, .01), (.034, .40), (.030, .41), (.001, .41)], "GT_Linen", 16)
        k.join(r, pointing((.48 + .03 * (i % 2), -.26 + .074 * i, 1.004 + (.0 if i < 4 else .06)), (1, .04 * i, 0)))
    k.lathe([(.04, 0), (.055, .01), (.05, .05), (.03, .065), (.025, .05), (.001, .045)], "GT_Bronze", 20, (-.16, .22, .97))
    return k


def basin():
    k = Kit("GT_Basin")
    k.lathe([(2.05, 0), (2.05, .12), (2.0, .16), *torus(1.98, .17, .27, 5), (1.95, .30), (1.93, .34), (1.93, .62), *cyma(1.94, .64, 2.06, .76), (2.08, .80), (2.08, .87), (2.04, .90), (1.74, .90), (1.70, .86), (1.68, .40), (.001, .34)], "GT_Green", 96)
    k.lathe([(1.70, .74), (.001, .74)], "GT_Water", 64)
    for i in range(16):  # reeded panels round it
        q = Kit("p", i)
        q.box(-.24, -.02, .37, .24, .03, .59, "GT_Pale", .012, "k")
        great_eye(q, np.array([[1, 0, 0, 0], [0, 1, 0, -.02], [0, 0, 1, .48], [0, 0, 0, 1]], float), .11, "GT_Pale", "GT_Red")
        k.join(q, turn(360 * i / 16) @ turn(0, 0, -1.935, 0))
    k.lathe([(.34, .34), (.30, .50), (.20, .66), (.16, .90), (.18, 1.10), (.30, 1.20), (.62, 1.34), (.70, 1.44), (.68, 1.46), (.60, 1.40), (.20, 1.30), (.001, 1.29)], "GT_Pale", 56, wobble=lambda t, z, q: q * (1 + (.03 * abs(math.cos(8 * t)) if 1.2 < z < 1.45 else 0)))
    k.lathe([(.60, 1.405), (.001, 1.405)], "GT_Water", 40)
    k.lathe([(.10, 1.30), (.07, 1.40), (.05, 1.52), (.08, 1.60), (.06, 1.70), (.001, 1.76)], "GT_Bronze", 24)
    return k


def ossuary():
    """Stone boxes of bones, stacked as they came, and the long ones laid like firewood."""
    k = Kit("GT_Ossuary")
    n = 0
    for z, rows in ((0, ((-.44, -.42), (.44, -.42), (-.44, .42), (.44, .42))), (.56, ((-.42, .40), (.46, .44)))):
        for x, y in rows:
            n += 1
            q = Kit("box", n)
            w, d, h = .40, .32, .42
            q.box(-w, -d, 0, w, d, h, "GT_Rough" if n % 2 else "GT_Pale", .02, "b")
            q.frame(-w + .05, .05, w - .05, h - .05, [(0, 0), (.012, .012), (.03, .012), (.04, 0)], "GT_Pale", -d)
            great_eye(q, np.array([[1, 0, 0, 0], [0, 1, 0, -d], [0, 0, 1, h / 2], [0, 0, 0, 1]], float), .15, "GT_Pale", "GT_Red")
            q.box(-w - .02, -d - .02, h, w + .02, d + .02, h + .05, "GT_Pale", .012, "")
            q.box(-w + .05, -d + .05, h + .05, w - .05, d - .05, h + .11, "GT_Pale", .025, "b")
            k.join(q, turn(k.rng.uniform(-5, 5), x, y, z))
    for row in range(5):
        for i in range(15 - row):
            x = -.78 + .108 * (i + row * .5) + k.rng.uniform(-.01, .01)
            halls.bone(k, k.rng.uniform(.40, .47), pointing((x, -.76 + k.rng.uniform(-.03, .03), .585 + .045 * row), (k.rng.uniform(-.05, .05), 1, k.rng.uniform(-.02, .02))), k.rng.uniform(.011, .016), row * 20 + i)
    return k


def plinth():
    k = Kit("GT_Plinth")
    k.box(-1.1, -1.1, 0, 1.1, 1.1, .18, "GT_Dark", .02, "b")
    for s in range(4):
        q = Kit("s", s)
        q.run([(1.0, .18), (1.0, .24), *cyma(.99, .26, .90, .36), (.89, .38), (.89, .80), *cyma(.90, .82, 1.0, .93), (1.02, .95), (1.02, 1.0), (.5, 1.0)], -.89, .89, "GT_Pale", 4, False)
        for u in (-1, 1):
            pass
        panel(q, -.72, .42, .72, .77, "GT_Red", -.89)
        k.join(q, turn(90 * s))
    prof = [(1.0, .18), (1.0, .24), *cyma(.99, .26, .90, .36), (.89, .38), (.89, .80), *cyma(.90, .82, 1.0, .93), (1.02, .95), (1.02, 1.0)]
    for s in range(4):  # the corners of its mouldings
        c = Kit("corner", s)
        c.grid([[(.89, -r, z), (r, -r, z)] for r, z in prof], "GT_Pale")
        c.grid([[(r, -r, z), (r, -.89, z)] for r, z in prof], "GT_Pale")
        k.join(c, turn(90 * s))
    k.poly([(-1.02, -1.02, 1.0), (1.02, -1.02, 1.0), (1.02, 1.02, 1.0), (-1.02, 1.02, 1.0)], "GT_Pale", (0, 0, 1))
    return k


def chunk(k, m, size, seed, dressed=.4):
    """A broken piece of masonry: some of it still flat and polished, the rest torn."""
    import bmesh
    from mathutils import Vector
    rng = np.random.default_rng(seed)
    a = np.array(size) * .5
    P = []
    for _ in range(26):
        q = rng.uniform(-1, 1, 3)
        q /= np.max(np.abs(q)) ** .8 + 1e-6
        P.append(q * a * rng.uniform(.82, 1.0, 3))
    bm = bmesh.new()
    for p in P:
        bm.verts.new(p)
    g = bmesh.ops.convex_hull(bm, input=bm.verts[:])
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    del g
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=2, use_grid_fill=True)
    bm.normal_update()
    for v in bm.verts:
        n = np.array(v.normal)
        f = np.array(v.co)
        d = .035 * max(size) * (math.sin(f[0] * 17 / max(size) + seed) * math.cos(f[1] * 13 / max(size)) + .5 * math.sin(f[2] * 31 / max(size) + 2 * seed))
        if f[2] < -a[2] * .6:
            d *= .2
        v.co = Vector(f + n * d)
    q = Kit("chunk", seed)
    lo = min(v.co.z for v in bm.verts)
    q.v = [(v.co.x, v.co.y, v.co.z - lo) for v in bm.verts]
    bm.verts.index_update(), bm.normal_update()
    s = q.shift()
    A, B = q.mat("GT_Rough"), q.mat("GT_Pale" if seed % 2 else "GT_Blocks")
    for f in bm.faces:
        n = np.abs(np.array(f.normal))
        ax = int(np.argmax(n))
        uv = [i for i in range(3) if i != ax]
        q.f.append([v.index for v in f.verts])
        q.uv.append([((v.co[uv[0]] + s[0]) / 4, (v.co[uv[1]] + s[1]) / 4) for v in f.verts])
        q.slot.append(B if n[ax] > .97 and rng.random() < dressed + .4 else A)
    bm.free()
    k.join(q, m)


def rubble(letter):
    k = Kit("GT_Rubble_" + letter)
    big = {"A": ((.75, .5, .42), (.4, .45, .3)), "B": ((.55, .5, .35), (.5, .35, .28), (.4, .3, .3)), "C": ((.42, .34, .25),)}[letter]
    s0 = ord(letter) * 7
    for i, s in enumerate(big):
        a = i * 2.2
        chunk(k, turn(k.rng.uniform(0, 360), .30 * i * math.cos(a), .34 * i * math.sin(a), 0), s, s0 + i)
    for i in range(34):
        r, a = .25 + abs(k.rng.gauss(0, .32)), k.rng.uniform(0, 6.28)
        q = k.rng.uniform(.03, .13) * (1.2 - min(1, r) * .5)
        if i < 14:
            chunk(k, turn(k.rng.uniform(0, 360), r * math.cos(a), r * math.sin(a), -.01), (2 * q, 1.5 * q, 1.2 * q), s0 + 20 + i)
        else:
            c = Kit("grit", i)
            c.box(-q * .3, -q * .25, 0, q * .3, q * .25, q * .35, "GT_Rough", q * .1, "b")
            k.join(c, turn(k.rng.uniform(0, 360), r * 1.2 * math.cos(a), r * 1.2 * math.sin(a), -.004))
    n = 28  # the dust it lies in
    rows = [[((r * (1 + .16 * math.sin(3 * t + s0) + .1 * math.sin(7 * t))) * math.cos(t), (r * (1 + .16 * math.sin(3 * t + s0) + .1 * math.sin(7 * t))) * math.sin(t), h) for t in np.linspace(0, 2 * math.pi, n, endpoint=False)]
            for r, h in ((.84, -.004), (.6, .02), (.3, .06), (.001, .08))]
    k.grid(rows, "GT_Dirt", close_u=True, flip=False)
    return k


def eye_floor():
    """Ten metres of black and white stone under the last guardian: the open eye."""
    k = Kit("GT_EyeFloor")
    z = .012

    def band(o0, o1, slot, parts):
        n = len(o0)
        for p in range(parts):
            i0, i1 = p * n // parts, (p + 1) * n // parts
            ids = [i % n for i in range(i0, i1 + 1)]
            slab(k, [o0[i] for i in ids] + [o1[i] for i in ids[::-1]], slot, z)
    N = 96
    T = np.linspace(-1, 1, N // 2 + 1)
    lids = lambda w, h: [(w * u, -h * math.cos(u * math.pi / 2) ** .85) for u in T] + [(w * u, h * math.cos(u * math.pi / 2) ** .85) for u in T[::-1][1:-1]]  # noqa: E731
    outer, inner = lids(5.6, 3.3), lids(4.9, 2.75)
    band(outer, inner, "GT_Dark", 32)
    c = lambda r: [(r * math.cos(t - math.pi / 2), r * math.sin(t - math.pi / 2)) for t in np.linspace(0, 2 * math.pi, N, endpoint=False)]  # noqa: E731
    # The white: from the iris to the lids, by the same angle.
    I = c(2.15)

    def reach(t):
        d = np.array([math.cos(t), math.sin(t)])
        lo, hi = 2.15, 6.0
        for _ in range(30):
            m = (lo + hi) / 2
            x, y = d * m
            ok = abs(x) < 4.9 and abs(y) < 2.75 * max(0, math.cos(x / 4.9 * math.pi / 2)) ** .85
            lo, hi = (m, hi) if ok else (lo, m)
        return d * lo
    for i in range(24):
        a0, a1 = 2 * math.pi * i / 24, 2 * math.pi * (i + 1) / 24
        t = np.linspace(a0, a1, 6)
        slab(k, [(2.15 * math.cos(q), 2.15 * math.sin(q)) for q in t][::-1] + [tuple(reach(q)) for q in t], "GT_Pale" if i % 2 else "GT_Grey", z)
    del I
    band(c(2.15), c(1.95), "GT_Bronze", 16)
    for i in range(32):
        a = np.linspace(2 * math.pi * i / 32, 2 * math.pi * (i + 1) / 32, 4)
        slab(k, [(1.95 * math.cos(q), 1.95 * math.sin(q)) for q in a] + [(1.0 * math.cos(q), 1.0 * math.sin(q)) for q in a[::-1]], ("GT_Green", "GT_Yellow", "GT_Green", "GT_Purple")[i % 4], z)
    band(c(1.0), c(.90), "GT_Gold", 12)
    slab(k, c(.90), "GT_Dark", z)
    return k


# ---- gates -------------------------------------------------------------------------------------------------------------------------------------------
def both(name, make, thick):
    k = Kit(name)
    f = Kit("front")
    make(f)
    for s in (0, 180):
        k.join(f, turn(s) @ turn(0, 0, -thick, 0))
    return k


def gate_stone():
    """Fills the great arch: 6 m wide, 11 high, two leaves of stone clad with bronze, the eye over the joint. It goes down into the floor."""
    def face(k):
        hole = niche_hole(5.97, 0, 10.97, 36)
        k.poly([(x, 0, z) for x, z in hole], "GT_Dark", (0, -1, 0))
        k.grid([[(x, 0, z) for x, z in hole], [(x, .45, z) for x, z in hole]], "GT_Pale", flip=False)
        r = 5.97 / 2
        for s in (-1, 1):
            for z0, z1 in ((.25, 1.9), (2.15, 4.3), (4.55, 6.6)):
                panel(k, min(s * .16, s * 2.75), z0, max(s * .16, s * 2.75), z1, "GT_Blocks", -.0, "GT_Bronze")
                x0, x1 = sorted((s * .55, s * 2.36))
                panel(k, x0, z0 + .38, x1, z1 - .38, "GT_Red" if z0 < 1 else "GT_Purple", -.02, "GT_Bronze")
                for x in (min(s * .16, s * 2.75) + .10, max(s * .16, s * 2.75) - .10):  # nail heads as big as fists
                    for z in np.linspace(z0 + .1, z1 - .1, 5):
                        n = Kit("nail", int(x * 100 + z))
                        n.lathe([(.075, 0), (.07, .02), (.045, .045), (.001, .055)], "GT_Bronze", 16)
                        k.join(n, lying(x, -.09, z))
        k.box(-.09, -.12, .1, .09, .02, 6.7, "GT_Bronze", .02, "k")
        k.box(-r + .02, -.16, 6.72, r - .02, .02, 7.02, "GT_Bronze", .03, "k")
        for i in range(12):
            q = Kit("ray", i)
            a = math.radians(-82.5 + 15 * i)
            q.box(-.05, -.07, 2.15, .05, .02, 2.72, "GT_Bronze", .015, "k")
            c, s = math.cos(a), math.sin(a)
            k.join(q, np.array([[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 7.99], [0, 0, 0, 1]], float))
        great_eye(k, np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 8.75], [0, 0, 0, 1]], float), 1.75)
        for s in (-1, 1):  # rings
            t = np.linspace(0, 2 * math.pi, 33)
            k.tube([(s * .62 + .30 * math.sin(u), -.17 - .02 * math.cos(u), 1.98 - .30 + .30 * math.cos(u)) for u in t], .035, "GT_Bronze", 10)
            b = Kit("boss", s)
            b.lathe([(.16, 0), (.15, .05), (.09, .09), (.06, .16), (.001, .18)], "GT_Bronze", 24)
            k.join(b, lying(s * .62, -.02, 2.03))
    return both("GreatGateStone", face, .45)


SMALL = [(-1.0, 0), (-1.0, 1.0), (-1.0, 2.0)] + [(-math.cos(a), 2.0 + math.sin(a)) for a in np.linspace(0, math.pi, 21)][1:-1] + [(1.0, 2.0), (1.0, 1.0), (1.0, 0)]


def gate_bronze():
    def face(k):
        P = [(x * .995, z * .998) for x, z in SMALL]
        k.poly([(x, 0, z) for x, z in P], "GT_Bronze", (0, -1, 0))
        k.grid([[(x, 0, z) for x, z in P], [(x, .16, z) for x, z in P]], "GT_Bronze")
        for s in (-1, 1):
            for z0, z1 in ((.10, .68), (.76, 1.34), (1.42, 1.98)):
                x0, x1 = sorted((s * .05, s * .93))
                k.frame(x0, z0, x1, z1, [(0, 0), (.01, .03), (.04, .035), (.07, .02), (.09, .0)], "GT_Bronze")
                k.frame(x0 + .16, z0 + .13, x1 - .16, z1 - .13, [(0, 0), (.02, .02), (.04, .02), (.06, 0)], "GT_Gold")
                for x in np.linspace(x0 + .025, x1 - .025, 6):
                    for z in (z0 + .02, z1 - .02):
                        n = Kit("nail", int(x * 1000 + z * 7))
                        n.lathe([(.016, 0), (.014, .010), (.001, .015)], "GT_Gold", 10)
                        k.join(n, lying(x, -.03, z))
        k.box(-.03, -.045, .03, .03, .01, 2.0, "GT_Bronze", .012, "k")
        k.box(-.98, -.05, 2.0, .98, .01, 2.09, "GT_Bronze", .015, "k")
        great_eye(k, np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 2.45], [0, 0, 0, 1]], float), .60)
    return both("GreatGateBronze", face, .16)


def gate_hidden():
    """Looks like the wall it is part of; only the joint at its foot is cleaner than the others."""
    k = Kit("GreatGateHidden")
    f = Kit("face")
    halls.ashlar(f, -1.0, 1.0, .0, 3.0, "GT_Rough", [(-9, 9, -8, 10)])
    for s in (0, 180):
        k.join(f, turn(s) @ turn(0, 0, -.32, 0))
    k.grid([[(x, -.28, z) for x in (-1, 1)] for z in (0, 3)], "GT_Dark")
    k.grid([[(x, .28, z) for x in (1, -1)] for z in (0, 3)], "GT_Dark")
    k.poly([(-1, -.30, 3.0), (1, -.30, 3.0), (1, .30, 3.0), (-1, .30, 3.0)], "GT_Rough", (0, 0, 1))
    return k


def seal(turned):
    """A bronze wheel in a stone stand, as wide as a man's arms: hands in the holes, and a quarter turn."""
    k = Kit("GreatSealTurned" if turned else "GreatSeal")
    k.box(-1.0, -.42, 0, 1.0, .46, .16, "GT_Dark", .02, "b")
    k.box(-.92, -.34, .16, .92, .42, .30, "GT_Pale", .02, "b")
    for s in (-1, 1):
        q = Kit("p", s)
        q.box(-.13, -.24, .30, .13, .38, 2.18, "GT_Pale", .02, "b")
        q.frame(-.10, .42, .10, 2.06, [(0, 0), (.012, .012), (.03, .012), (.04, 0)], "GT_Pale", -.24)
        k.join(q, turn(0, s * .82, 0, 0))
    k.box(-1.0, -.32, 2.18, 1.0, .44, 2.30, "GT_Pale", .025, "")
    k.run(cornice(.30, 2.30, .16, .10), -.96, .96, "GT_Pale")
    k.box(-.96, -.30, 2.30, .96, .42, 2.46, "GT_Pale", .02, "b")
    k.box(-.70, .10, .30, .70, .40, 2.18, "GT_Purple", .01, "bk")
    w = Kit("wheel")
    w.lathe([(.68, 0), (.70, .03), (.70, .12), (.66, .16), (.56, .16), (.53, .12), (.53, .06), (.50, .05)], "GT_Bronze", 72)
    w.lathe([(.50, .05), (.44, .05), (.43, .10), (.40, .12), (.36, .10), (.35, .05), (.24, .05)], "GT_Bronze", 64)
    for i in range(8):  # grips
        g = Kit("g", i)
        g.tube([(.44, 0, .07), (.47, 0, .13), (.54, 0, .18), (.62, 0, .18), (.68, 0, .12)], .024, "GT_Gold" if i == 0 else "GT_Bronze", 10)
        w.join(g, turn(45 * i))
    for i in range(24):
        n = Kit("n", i)
        n.lathe([(.016, 0), (.014, .012), (.001, .018)], "GT_Gold", 10)
        w.join(n, turn(15 * i + 7.5, 0, 0, 0) @ turn(0, .61, 0, .158))
    a = math.radians(90 if turned else 0)
    c, s = math.cos(a), math.sin(a)
    k.join(w, np.array([[1, 0, 0, 0], [0, 0, -1, .06], [0, 1, 0, 1.24], [0, 0, 0, 1]], float) @ np.array([[c, -s, 0, 0], [s, c, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]], float))
    m = np.array([[c, 0, s, 0], [0, 1, 0, .02], [-s, 0, c, 1.24], [0, 0, 0, 1]], float)
    great_eye(k, m, .34, "GT_Bronze", "GT_Gold")
    for i in range(5):  # worn marks on the step: how far it goes
        k.box(-.5 + .25 * i - .012, -.345, .20, -.5 + .25 * i + .012, -.33, .27, "GT_Gold", .004, "k")
    return k


def great_door(name, h, inside):
    """The way in and out: two bronze leaves in a stone frame, 4 m wide."""
    k = Kit(name)
    f = .50
    for s in (-1, 1):
        a, b = sorted((s * (2.0 - f), s * 2.0))
        k.box(a, -.46, 0, b, .50, h, "GT_Pale", .03, "b" if inside else "bk")
        k.box(a + .10, -.50, .5, b - .10, -.44, h - .1, "GT_Pale", .02, "k")
        k.box(a - .03, -.50, 0, b + .03, .50, .42, "GT_Dark", .03, "bk")
    w = 2.0 - f
    top = h - .62 if inside else h
    if inside:
        k.box(-2.0, -.46, h - .62, 2.0, .50, h, "GT_Pale", .03, "k")
        k.run(cornice(.46, h, .40, .34), -2.0, 2.0, "GT_Pale", 6)
        k.box(-2.0, -.46, h, 2.0, .5, h + .40, "GT_Pale", .02, "kb")
        great_eye(k, np.array([[1, 0, 0, 0], [0, 1, 0, -.46], [0, 0, 1, h - .31], [0, 0, 0, 1]], float), .46)
    for s in (-1, 1):
        a, b = sorted((s * .012, s * w))
        k.box(a, -.10, .02, b, .10, top, "GT_Bronze", .012, "bk")
        z, i = .16, 0
        while z < top - .25:
            zz = min(z + (.62 if i % 2 else 1.12), top - .02 if not inside else top - .14)
            if zz - z > .3:
                k.frame(a + .10, z, b - .10, zz, [(0, 0), (.015, .035), (.06, .04), (.10, .02), (.12, .0)], "GT_Bronze", -.10)
                if i % 2 == 0 and zz - z > .9:
                    great_eye(k, np.array([[1, 0, 0, (a + b) / 2], [0, 1, 0, -.10], [0, 0, 1, (z + zz) / 2], [0, 0, 0, 1]], float), .42, "GT_Bronze", "GT_Gold")
                else:
                    k.frame(a + .32, z + .18, b - .32, max(z + .30, zz - .18), [(0, 0), (.02, .02), (.045, .02), (.06, 0)], "GT_Gold", -.10)
                for x in np.linspace(a + .06, b - .06, 7):
                    n = Kit("nail", int(x * 1000 + z * 10))
                    n.lathe([(.032, 0), (.028, .018), (.001, .030)], "GT_Bronze", 12)
                    k.join(n, lying(x, -.10, z - .05))
            z, i = zz + .10, i + 1
        ring = np.linspace(0, 2 * math.pi, 29)
        k.tube([(s * .24 + .13 * math.sin(u), -.17, 1.16 + .13 * math.cos(u)) for u in ring], .020, "GT_Gold", 9)
        b_ = Kit("lion", s)
        b_.lathe([(.075, 0), (.07, .03), (.045, .06), (.03, .09), (.001, .10)], "GT_Bronze", 18)
        k.join(b_, lying(s * .24, -.10, 1.30))
    k.box(-w, -.46, 0, w, .5, .03, "GT_Dark", .01, "b")
    return k


PIECES = {
    "GT_Sarcophagus": sarcophagus, "GT_SarcophagusOpen": sarcophagus_open, "GT_Jars_A": lambda: jars("A"), "GT_Jars_B": lambda: jars("B"), "GT_Desk": desk, "GT_Basin": basin, "GT_Ossuary": ossuary, "GT_Plinth": plinth,
    "GT_Rubble_A": lambda: rubble("A"), "GT_Rubble_B": lambda: rubble("B"), "GT_Rubble_C": lambda: rubble("C"), "GT_EyeFloor": eye_floor,
    "GreatGateStone": gate_stone, "GreatGateBronze": gate_bronze, "GreatGateHidden": gate_hidden, "GreatSeal": lambda: seal(False), "GreatSealTurned": lambda: seal(True),
    "GreatDoorInside": lambda: great_door("GreatDoorInside", 8.0, True), "GreatDoorOutside": lambda: great_door("GreatDoorOutside", 3.0, False),
}
