"""The massage table (docs/design/concubines.md): a colony-built one of oiled timber and salvaged steel, padded in stitched hide.

  PYTHONPATH=tools/massage_table python3 tools/lab_grave/make.py -- "table:table()" <out folder> <scans folder> 4096 2

Frame as in tools/worker_mechs/kit.py: x forward (the head end), y left, z up, metres. 1.90 x 0.70 m, the padding 0.82 m high
(drawn at 0.72, then `raised`): those two are what the clips of somebody lying down are made for.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "lab_grave"))
from lab import AX, Matrix, R, T, Vector, bmesh, box, bpy, curve, cyl, kit, lathe, model, noise, np, patches, prism, tube  # noqa: E402

for k in ("hide", "hide2", "cotton", "towel"):
    if k not in kit.MI:
        kit.MI[k] = len(kit.MATS)
        kit.MATS.append(k)
assert len(kit.MATS) < 64  # paint.py keeps the surface's number in 64ths
WOOD = dict(scan="Wood060", tile=.62, tint=(112, 80, 52), detail=.75, rough=.62, rvar=.9, bump=.0009)
PALETTE = {
    "hide": dict(scan="Leather037", tile=.24, tint=(92, 58, 38), detail=1.0, rough=.52, rvar=1.2, bump=.0004),
    "hide2": dict(scan="Leather026", tile=.34, tint=(118, 82, 56), detail=.35, rough=.42, rvar=.9, bump=.0003),
    "cotton": dict(scan="Fabric030", tile=.13, tint=(186, 178, 160), detail=.55, rough=.93, bump=.0004),
    "towel": dict(scan="Fabric061", tile=.042, tint=(138, 92, 70), detail=.28, rough=.97, bump=.0006),
    "linen": dict(scan="Fabric061", tile=.042, tint=(118, 122, 104), detail=.28, rough=.97, bump=.0006),
    "steel": dict(scan="Metal012", tile=.30, tint=(104, 101, 96), detail=1.2, rough=.46, metal=1, bump=.00012),
    "gun": dict(scan="Metal012", tile=.22, tint=(62, 60, 57), detail=1.2, rough=.50, metal=1, bump=.00012),
    "carapace2": dict(scan="Porcelain001", tile=.2, tint=(92, 62, 40), detail=.9, rough=.26, rvar=.9, bump=.0001),
    "carapace": dict(scan="Porcelain001", tile=.2, tint=(150, 142, 122), detail=.9, rough=.34, rvar=.9, bump=.0001),
    "stone": dict(scan="Concrete034", tile=.12, tint=(58, 58, 58), detail=.8, rough=.42, bump=.0002),
    "soil": (62, 52, 42),
}
for a in range(3):
    PALETTE["plank_" + "xyz"[a]] = dict(WOOD, along=(a, "u"))
    PALETTE["bark_" + "xyz"[a]] = dict(WOOD, scan="Wood051", tile=.5, tint=(134, 108, 78), along=(a, "u"))  # a lighter wood for the shelf

for k in ("hide", "hide2", "cotton", "towel"):
    kit.PALETTE[k] = PALETTE[k]

X0, X1, HALF, DECK, TOP = -.95, .665, .35, .662, .722  # the padding: its ends, half its width, where it lies and how high it is
SEAMS = (-.52, -.10, .33)


def pad_z(x, y):
    """How high the padding is there: rounded at its rim, drawn down at the seams, sat a little hollow along the middle."""
    d = min(x - X0, X1 - x, HALF - abs(y))
    r = .034
    z = TOP - (r - math.sqrt(max(0, r * r - (r - d) ** 2)) if d < r else 0)
    z -= .005 * math.exp(-(y / .17) ** 2) * (1 - math.exp(-(d / .12) ** 2))
    s = min(abs(x - q) for q in SEAMS)
    pucker = .5 + .5 * noise.noise(Vector((x * 9, y * 46, 3)))
    z -= .0058 * math.exp(-(s / .007) ** 2) + .0032 * pucker * math.exp(-(s / .030) ** 2)
    rim = math.exp(-(d / .045) ** 2)
    z += .0024 * rim * noise.noise(Vector((x * 34, y * 34, 7))) + .0022 * noise.noise(Vector((x * 7, y * 9, 1)))
    return z


def padding(nx=150, ny=62):
    bm = bmesh.new()

    def spread(lo, hi, n):  # closer together at the rim
        return [lo + (hi - lo) * (.5 - .5 * math.cos(math.pi * (.10 + .80 * i / n)) - .0245) / .951 for i in range(n + 1)]
    xs, ys = spread(X0, X1, nx), spread(-HALF, HALF, ny)
    xs[0], xs[-1], ys[0], ys[-1] = X0, X1, -HALF, HALF
    top = [[bm.verts.new((x, y, pad_z(x, y))) for y in ys] for x in xs]
    for i in range(nx):
        for j in range(ny):
            bm.faces.new((top[i][j], top[i + 1][j], top[i + 1][j + 1], top[i][j + 1]))
    ring = [top[i][0] for i in range(nx + 1)] + [top[nx][j] for j in range(1, ny + 1)] + [top[i][ny] for i in range(nx - 1, -1, -1)] + [top[0][j] for j in range(ny - 1, 0, -1)]
    last = ring
    for z, out in ((DECK + .018, .0035), (DECK - .012, .001), (DECK - .044, -.002)):  # over the edge and down the frame, where it is nailed
        row = []
        for v in ring:
            x, y = v.co.x, v.co.y
            nxt = Vector((1 if x > X1 - .001 else -1 if x < X0 + .001 else 0, 1 if y > HALF - .001 else -1 if y < -HALF + .001 else 0, 0))
            w = .0022 * noise.noise(Vector((x * 30, y * 30, z * 20)))
            row.append(bm.verts.new(Vector((x, y, z + w * (z < DECK - .03) * 1.4)) + nxt.normalized() * (out + w - (.004 if nxt.length > 1.1 else 0))))
        n = len(ring)
        for k in range(n):
            bm.faces.new((last[k], row[k], row[(k + 1) % n], last[(k + 1) % n]))
        last = row
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def stitches(p, pts, up, mat="cotton", r=.0008, every=.0085):
    """A row of thread along pts, each stitch half in the hide."""
    P = [Vector(q) for q in pts]
    left = 0.0
    for a, b in zip(P, P[1:]):
        d = (b - a).length
        while left < d:
            c = a.lerp(b, left / d)
            z = Vector(up(c) if callable(up) else up).normalized()
            x = (b - a).normalized()
            m = Matrix((x, z.cross(x), z)).transposed().to_4x4()
            m.translation = c
            p.add(cyl(r, every * .62, 0, 5), m @ AX["x"], mat)
            left += every
        left -= d


def patch(p, cx, cy, w, h, turn, seed):
    """A sewn-on repair that follows the padding."""
    bm = bmesh.new()
    n = 14
    m = R("z", turn)

    def at(u, v, up):
        g = 1 + .05 * noise.noise(Vector((u * 2, v * 2, seed)))
        q = m @ Vector((u * w / 2 * g, v * h / 2 * g, 0))
        k = max(abs(u), abs(v))
        return Vector((cx + q.x, cy + q.y, pad_z(cx + q.x, cy + q.y) + up * (1 if k < .97 else .1)))
    V = [[bm.verts.new(at(i / n * 2 - 1, j / n * 2 - 1, .0019)) for j in range(n + 1)] for i in range(n + 1)]
    for i in range(n):
        for j in range(n):
            bm.faces.new((V[i][j], V[i + 1][j], V[i + 1][j + 1], V[i][j + 1]))
    p.add(bm, None, "hide2")
    e = .90
    edge = [(-e + 2 * e * k / 10, -e) for k in range(10)] + [(e, -e + 2 * e * k / 10) for k in range(10)] + [(e - 2 * e * k / 10, e) for k in range(10)] + [(-e, e - 2 * e * k / 10) for k in range(11)]
    stitches(p, [at(u, v, .0024) for u, v in edge], (0, 0, 1))


def sheet():
    """The cotton sheet, laid over the foot half and let fall by a cloth simulation; its near end is turned back."""
    sc = bpy.context.scene
    lo, hi = X0 + .035, -.02
    n, m = 84, 100
    wide = .97
    bm = bmesh.new()
    fold = .16  # how much of its end is turned back on itself
    V = []
    for i in range(n + 1):
        s = (hi + fold - lo) * i / n
        for j in range(m + 1):
            y = (j / m - .5) * wide * (1 + .02 * math.sin(i * .21))
            x, z = lo + s, TOP + .012
            if x > hi:  # back over itself, a shade askew
                x, z = hi - (x - hi) + .03 * y, z + .020 - .006 * (x - hi) / fold
            elif i > n * .8:
                x += .03 * y * (x - lo) / (hi - lo)
            V.append(bm.verts.new((x, y, z + .008 * noise.noise(Vector((x * 7, y * 11, 2))))))
    for i in range(n):
        for j in range(m):
            a = i * (m + 1) + j
            bm.faces.new((V[a], V[a + m + 1], V[a + m + 2], V[a + 1]))
    me = bpy.data.meshes.new("sheet")
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("sheet", me)
    sc.collection.objects.link(o)
    hm = bpy.data.meshes.new("under")
    b = padding(60, 34)
    b.to_mesh(hm)
    b.free()
    h = bpy.data.objects.new("under", hm)
    sc.collection.objects.link(h)
    c = h.modifiers.new("c", "COLLISION")
    h.collision.thickness_outer = .004
    h.collision.cloth_friction = 30
    c = o.modifiers.new("c", "CLOTH")
    c.settings.quality = 7
    c.settings.mass = .22
    c.settings.tension_stiffness = c.settings.compression_stiffness = 30
    c.settings.bending_stiffness = .9
    c.settings.shrink_min = -.004  # a little too much cloth: that is what lies in folds
    c.settings.air_damping = 2
    c.collision_settings.distance_min = .003
    c.collision_settings.use_self_collision = True
    c.collision_settings.self_distance_min = .003
    c.point_cache.frame_end = 70
    for f in range(1, 71):
        sc.frame_set(f)
    t = o.modifiers.new("t", "SOLIDIFY")
    t.thickness, t.offset = .0024, 1
    w = o.modifiers.new("w", "SMOOTH")
    w.factor, w.iterations = .5, 5
    done = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    out = bmesh.new()
    out.from_mesh(done)
    for x in (o, h):
        bpy.data.objects.remove(x)
    sc.frame_set(1)
    return out


def folded(p, at, size, layers, mat, turn, seed):
    """A towel folded over and over: each fold a soft slab, round at the front, a little out of line, with a sewn band."""
    g = random.Random(seed)
    lx, ly, h = size
    for k in range(layers):
        z = h / layers
        m = T(*at) @ R("z", turn + g.uniform(-2, 2)) @ T(g.uniform(-.004, .004), g.uniform(-.004, .004), z * (k + .5))
        bm = box((lx, ly, z * 1.02), z * .46, 4)
        bmesh.ops.subdivide_edges(bm, edges=[e for e in bm.edges if e.calc_length() > .05], cuts=9, use_grid_fill=True)
        for v in bm.verts:
            q = Vector((v.co.x * 14, v.co.y * 14, seed + k * 1.7))
            v.co.z += .0035 * noise.noise(q) + .0012 * noise.noise(q * 3)
            v.co += .0018 * noise.noise_vector(q * 1.4)
        p.add(bm, m, mat)
    for s in (-1, 1):
        p.add(box((lx * .93, .004, .0016), .0006, 1), T(*at) @ R("z", turn) @ T(0, s * ly * .36, h + .0010), "cotton")


def rolled(p, at, r, length, mat, turn, seed):
    """A towel rolled up: a spiral one can see at its ends."""
    bm = bmesh.new()
    rounds, n, m = 4.2, 96, 12
    rows = []
    for i in range(n + 1):
        t = i / n
        a = 2 * math.pi * rounds * t
        q = r * (.10 + .90 * t)
        rows.append([bm.verts.new((q * math.cos(a), (j / m - .5) * length + .004 * noise.noise(Vector((t * 7, j, seed))), q * math.sin(a) + .0015 * noise.noise(Vector((t * 20, j * .7, seed))))) for j in range(m + 1)])
    for a, b in zip(rows, rows[1:]):
        for j in range(m):
            bm.faces.new((a[j], a[j + 1], b[j + 1], b[j]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=.0055)
    p.add(bm, T(*at) @ R("z", turn) @ T(0, 0, r), mat)
    for y in (-.28, .28):  # a cord round it
        last = [(2 * math.pi * rounds * t, r * (.10 + .90 * t) + .0025) for t in [1 - (1 - k / 22) / rounds for k in range(23)]]
        p.add(tube([(q * math.cos(a), y * length, q * math.sin(a)) for a, q in last], .0022, 6, 1), T(*at) @ R("z", turn) @ T(0, 0, r), "rope")


def board(p, size, at, mat, seed, rot=None, b=.004):
    """A sawn board: worn corners, not quite straight, a check or two at its ends."""
    bm = box(size, b, 3)
    long = max(range(3), key=lambda i: size[i])
    bmesh.ops.subdivide_edges(bm, edges=[e for e in bm.edges if e.calc_length() > size[long] * .6], cuts=14)
    for v in bm.verts:
        q = Vector((v.co.x * 5 + seed * 3.1, v.co.y * 5, v.co.z * 5))
        v.co += .0016 * noise.noise_vector(q) + .0006 * noise.noise_vector(q * 6)
    p.add(bm, T(*at) @ (rot or Matrix()), mat)


def raised(bm, by=.10, lo=.068, hi=.172):
    """The legs longer by that much between their ferrules and the lower rail, everything above with them: 0.82 m is the height the
    massage was filmed at (docs/design/concubines.md)."""
    for v in bm.verts:
        v.co.z += by * min(1, max(0, (v.co.z - lo) / (hi - lo)))


def table():
    M = model("MassageTable", dirt=.42, chips=.1, palette=PALETTE)
    M.relief = .26
    M.soft = [("hide", "hide2", patches(.34, .50, .78, seed=3, flat=.10)), ("plank_x", "bark_x", patches(.5, .60, .82, seed=8)), ("plank_z", "bark_z", patches(.4, .60, .82, seed=9))]
    p = M.part("Body")
    g = random.Random(4)
    # ---- the frame: four square legs, rails between them, a slatted shelf below ----
    legs = [(x, y) for x in (-.84, .55) for y in (-.292, .292)]
    for k, (x, y) in enumerate(legs):
        board(p, (.068, .068, DECK - .035), (x, y, (DECK - .035) / 2 + .012), "plank_z", k + 1, b=.007)
        p.add(lathe([(0, 0), (.026, 0), (.030, .004), (.030, .011), (.024, .014), (0, .014)], 24), T(x, y, 0), "rubber")
        p.add(box((.074, .074, .032), .003, 2), T(x, y, .048), "gun")  # a steel ferrule, pinned
        for s in (-1, 1):
            p.bolt(T(x, y + s * .0375, .048) @ AX["y" if s > 0 else "-y"], .0045, .003)
    for s in (-1, 1):
        board(p, (1.555, .030, .088), (-.1425, s * .327, DECK - .056), "plank_x", 11 + s)
        board(p, (1.33, .030, .058), (-.145, s * .292, .205), "plank_x", 15 + s)
    for x, k in ((-.915, 21), (.632, 22)):
        board(p, (.030, .62, .088), (x, 0, DECK - .056), "plank_y", k)
    for x in (-.84, .55):
        board(p, (.032, .522, .058), (x, 0, .205), "plank_y", 25 + x)
    for k, x in enumerate((-.5, -.12, .26)):  # what carries the deck
        board(p, (.045, .62, .060), (x, 0, DECK - .048), "plank_y", 31 + k)
    board(p, (1.58, .66, .016), (-.1425, 0, DECK - .010), "bark_x", 40, b=.002)
    y = -.225
    for k in range(6):  # shelf boards of different widths, a gap between each
        w = (.078, .070, .082, .066, .080, .074)[k]
        board(p, (1.375 + g.uniform(-.012, .012), w, .016), (-.145, y + w / 2 - .003, .243), "bark_x", 50 + k, R("z", g.uniform(-.25, .25)), .0025)
        for x in (-.80, .51):
            for q in (.25, .75):
                p.add(lathe([(.0042, -.001), (.0040, .0008), (.0025, .0016), (0, .0017)], 9), T(x + g.uniform(-.004, .004), y + w * q, .2512), "steel")
        y += w + .0055
    # ---- steel: corner plates, tie rods with turnbuckles at both ends, a splinted leg ----
    for x, y_ in legs:
        s, e = (1 if y_ > 0 else -1), (1 if x > 0 else -1)
        out = AX["y" if s > 0 else "-y"]
        pts = [(-.052, -.052), (.052, -.052), (.052, .030), (.020, .042), (-.052, .042)] if e > 0 else [(-.052, -.052), (.052, -.052), (.052, .042), (-.020, .042), (-.052, .030)]
        p.add(prism([(a, b) for a, b in pts], .004, .0012, 2), T(x + e * .008, s * .3445, DECK - .078), "gun")
        for a, b in ((-.036, -.036), (.036, -.036), (.036, .016), (-.036, .016)):
            p.bolt(T(x + e * .008 + a, s * .3470, DECK - .078 + b) @ out, .0062, .0046)
        p.add(box((.052, .004, .10), .0012, 2), T(x - e * .008, s * .3290, .225), "gun")
        for z in (.193, .257):
            p.bolt(T(x - e * .008, s * .3315, z) @ out, .0055, .0042)
    for x in (-.84, .55):
        for s in (-1, 1):
            a, b = Vector((x + s * .006, -s * .255, .26)), Vector((x + s * .006, s * .255, .575))
            p.add(tube([a, a.lerp(b, .5), b], .0045, 10, 3), None, "steel")
            for q in (a, b):
                p.add(box((.020, .030, .030), .003, 2), T(*q), "gun")
        a = Vector((x - .006, .255, .26)).lerp(Vector((x - .006, -.255, .575)), .24)
        m = T(*a) @ R("x", math.degrees(math.atan2(.51, .315)))
        p.add(lathe([(.0045, -.040), (.0085, -.040), (.0085, -.028), (.0068, -.024), (.0068, .024), (.0085, .028), (.0085, .040), (.0045, .040)], 6), m, "steel", smooth=False)
    x, y_ = legs[3]  # this one split once: two flats and clamps hold it
    for s in (-1, 1):
        p.add(box((.026, .005, .20), .0015, 2), T(x, y_ + s * .0375, .40), "steel")
        for z in (.33, .40, .47):
            p.bolt(T(x, y_ + s * .0405, z) @ AX["y" if s > 0 else "-y"], .0058, .0045)
    e_x, e_y = [lambda c, h=h: max(-h, min(h, c * h * 1.25)) for h in (.0352, .0418)]
    for z in (.365, .435):
        loop = []
        for a in range(4):  # wire, hard round the corners
            for t in (-1, 0, 1):
                d = math.radians(90 * a + 45 + 32 * t)
                loop.append((x + e_x(math.cos(d)), y_ + e_y(math.sin(d)), z + .0015 * math.sin(d)))
        p.add(tube(loop + loop[:1], .0021, 6, 1), None, "gun")
    # ---- the padding ----
    p.add(padding(), None, "hide")
    for q in SEAMS:
        for o in (-.0075, .0075):
            ys = [-.325 + .65 * k / 80 for k in range(81)]
            stitches(p, [(q + o, y, pad_z(q + o, y) + .0004) for y in ys], (0, 0, 1))
    rim = [(X0 + .02, -HALF - .003), (X1 - .02, -HALF - .003), (X1 + .001, -HALF + .012), (X1 + .003, 0), (X1 + .001, HALF - .012), (X1 - .02, HALF + .003), (X0 + .02, HALF + .003), (X0 - .001, HALF - .012), (X0 - .003, 0), (X0 - .001, -HALF + .012), (X0 + .02, -HALF - .003)]
    fine = []
    for a, b in zip(rim, rim[1:]):
        n = max(1, int(math.dist(a, b) / .05))
        fine += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n)]
    fine.append(rim[-1])
    p.add(tube([(x, y, DECK + .021 + .0012 * noise.noise(Vector((x * 9, y * 9, 5)))) for x, y in fine], .0042, 8, 2), None, "hide2")  # piping
    t = 0.0
    for a, b in zip(fine, fine[1:]):  # a nail with a domed head every few centimetres
        t += math.dist(a, b)
        if t < .038:
            continue
        t = 0.0
        x, y = b
        side = "x" if x > X1 - .015 else "-x" if x < X0 + .015 else "y" if y > 0 else "-y"
        p.add(lathe([(.0062, -.0008), (.0058, .0010), (.0040, .0026), (.0018, .0032), (0, .0033)], 10), T(x, y, DECK - .033 + g.uniform(-.0016, .0016)) @ T(*(AX[side] @ Vector((0, 0, -.0022)))) @ AX[side], "brass")
    patch(p, .085, .205, .135, .100, 12, 2)
    patch(p, .505, -.225, .080, .115, -9, 5)
    # ---- the face rest: a padded horseshoe on two steel arms with clamps ----
    c, ax, ay = Vector((.812, 0, .694)), .098, .092
    ring = []
    for k in range(41):
        a = math.radians(-146 + 292 * k / 40)
        end = 1 - .22 * max(0, abs(k / 20 - 1) - .82) / .18
        ring.append((c.x + ax * math.cos(a), c.y + ay * math.sin(a) * 1.05, c.z + .006 * math.cos(a), end))
    bm = bmesh.new()
    rows = []
    n = 20
    for k, (x, y, z, e) in enumerate(ring):
        a = math.radians(-146 + 292 * k / 40)
        o = Vector((math.cos(a), math.sin(a), 0))
        w = 1 + .05 * noise.noise(Vector((x * 40, y * 40, 1)))
        rows.append([bm.verts.new(Vector((x, y, z)) + o * (.040 * w * e * math.cos(2 * math.pi * i / n)) + Vector((0, 0, .028 * w * e * math.copysign(abs(math.sin(2 * math.pi * i / n)) ** .8, math.sin(2 * math.pi * i / n))))) for i in range(n)])
    for a, b in zip(rows, rows[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    for r, s in ((rows[0], 1), (rows[-1], -1)):
        q = bm.verts.new(sum((v.co for v in r), Vector()) / n + Vector((-.012, 0, 0)))
        for i in range(n):
            bm.faces.new((r[(i + 1) % n], r[i], q) if s > 0 else (r[i], r[(i + 1) % n], q))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, None, "hide")
    out = [(c.x + (ax + .040) * math.cos(a), (ay + .040) * 1.03 * math.sin(a), c.z - .004) for a in [math.radians(-140 + 7 * k) for k in range(41)]]
    p.add(tube(out, .0034, 8, 1), None, "hide2")
    stitches(p, [(c.x + (ax + .036) * math.cos(a), (ay + .036) * 1.03 * math.sin(a), c.z + .0115) for a in [math.radians(-138 + 6.9 * k) for k in range(41)]], lambda q: (q.x - c.x, q.y, .05), r=.0007)
    for s in (-1, 1):
        p.add(tube([(.45, s * .078, .600), (.62, s * .078, .600), (.70, s * .078, .604), (.745, s * .080, .640), (.775, s * .083, .655), (.87, s * .083, .655)], .0095, 14, 5), None, "steel")
        p.add(box((.050, .036, .050), .004, 2), T(.660, s * .078, .600), "gun")  # clamp on the end rail
        p.add(lathe([(.0045, 0), (.0045, .020), (.011, .021), (.0125, .026), (.0125, .036), (.010, .040), (0, .040)], 8), T(.660, s * .096, .600) @ AX["y" if s > 0 else "-y"], "rubber", smooth=False)
        for a in (-1, 1):
            p.bolt(T(.686, s * .078, .600 + a * .017) @ AX["x"], .0040, .003)
        p.add(box((.090, .030, .006), .0015, 2), T(.830, s * .083, .6655), "gun")
    # ---- what she works with, on the shelf ----
    z = .252
    folded(p, (-.62, -.02, z), (.30, .23, .046), 3, "towel", 3, 1)
    folded(p, (-.615, -.015, z + .049), (.285, .22, .040), 3, "linen", -4, 2)
    folded(p, (-.625, -.02, z + .092), (.27, .21, .032), 2, "cotton", 6, 3)
    rolled(p, (-.345, -.06, z), .044, .25, "linen", 5, 1)
    rolled(p, (-.245, -.05, z), .042, .24, "towel", -3, 2)
    cx, cy = .13, -.01  # an open crate of oils
    for s in (-1, 1):
        for k in range(2):
            board(p, (.30, .010, .044), (cx, cy + s * .100, z + .026 + k * .050), "plank_x", 70 + k + s, b=.0018)
            board(p, (.010, .19, .044), (cx + s * .145, cy, z + .026 + k * .050), "plank_y", 75 + k + s, b=.0018)
        for e in (-1, 1):
            board(p, (.018, .018, .100), (cx + s * .131, cy + e * .086, z + .052), "plank_z", 80 + s + e, b=.002)
            for k in range(2):
                p.add(lathe([(.003, -.001), (.0028, .0008), (0, .0014)], 8), T(cx + s * .131, cy + e * .1052, z + .026 + k * .05) @ AX["y" if e > 0 else "-y"], "steel")
    board(p, (.288, .188, .008), (cx, cy, z + .006), "bark_x", 90, b=.001)
    for k, (x, y, r, h) in enumerate(((-.095, -.045, .029, .118), (-.092, .040, .026, .132), (-.030, -.040, .025, .105), (-.028, .036, .030, .112), (.034, -.030, .024, .126))):
        m = T(cx + x, cy + y, z + .010)
        f = "carapace2" if k % 3 else "carapace"
        p.add(lathe([(0, 0), (r * .9, 0), (r, .004), (r * 1.01, h * .30), (r, h * .58), (r * .80, h * .70), (r * .40, h * .80), (r * .36, h * .94), (r * .46, h * .955), (r * .46, h), (r * .30, h)], 28), m, f)
        p.add(lathe([(0, h * .9), (r * .29, h * .9), (r * .33, h + .012), (r * .28, h + .015), (0, h + .015)], 14), m, "endgrain")
        p.add(tube([(r * .43 * math.cos(a), r * .43 * math.sin(a), h * .875 + .0012 * math.sin(3 * a)) for a in [2 * math.pi * q / 14 for q in range(15)]], .0016, 6, 1), m, "rope")
        p.add(box((r * 1.1, .0012, h * .24), .0004, 1), m @ R("z", 180 + g.uniform(-25, 25)) @ T(0, r * 1.008, h * .40), "cotton") if k in (1, 3) else None
    folded(p, (cx + .098, cy + .012, z + .011), (.060, .150, .070), 4, "linen", 0, 9)
    m = T(.405, .015, z)  # a bowl of smooth stones, warmed by the fire
    p.add(lathe([(0, .004), (.036, .004), (.040, 0), (.046, 0), (.050, .006), (.074, .030), (.088, .062), (.090, .066), (.086, .068), (.083, .064), (.070, .034), (.044, .014), (0, .011)], 44), m, "carapace2")
    for k, (x, y, h, s) in enumerate(((-.030, -.018, .034, 1.0), (.030, -.022, .036, .92), (.002, .034, .036, 1.05), (-.004, -.002, .060, .95), (.036, .024, .054, .78), (-.040, .024, .054, .74))):
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1)
        for v in bm.verts:
            v.co = Vector((v.co.x * .031, v.co.y * .025, v.co.z * .0125)) * s * (1 + .10 * noise.noise(v.co * 1.3 + Vector((k * 5, 0, 0))))
        p.add(bm, m @ T(x, y, h) @ R("z", 50 * k) @ R("x", g.uniform(-9, 9)), "stone")
    # ---- the sheet, last ----
    p.add(sheet(), None, "cotton")
    raised(p.bm)
    return M
