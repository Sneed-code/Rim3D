"""The Ordo Historia (docs/design/scenes.md, sneed 2026-12-24): the ship's teacher, a robot made to look like a woman of
forty-five, sitting in front of the cabinet that keeps her records and wired into it by the back of her collar. figure() is
her, cabinet() the cabinet and her chair. Frame: x forward, y left, z up, metres; the floor under the middle of her 2 m place
is 0. Every part is modelled where it belongs and turns about its pivot, which data/defs/Scenes/OrdoHistoria.json repeats."""
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "lab_grave"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lab import AX, SURFACES, Matrix, R, T, Vector, bmesh, box, bpy, curve, cyl, frame, kit, lathe, noise, np, prism, strand, tube  # noqa: E402
from human import Human  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402
from scipy.spatial import cKDTree  # noqa: E402

NEW = {
    "skin": dict(scan="Leather026", tile=0.055, tint=(186, 146, 126), detail=0.10, rough=0.56, rvar=0.30, bump=0.00006),
    "lip": dict(scan="Leather026", tile=0.05, tint=(140, 78, 74), detail=0.12, rough=0.36, rvar=0.3, bump=0.00012),
    "hair": dict(scan="Fabric030", tile=0.03, tint=(74, 65, 58), detail=0.9, rough=0.42, rvar=0.4, bump=0.00016),
    "wool": dict(scan="Fabric030", tile=0.14, tint=(86, 90, 92), detail=1.0, rough=0.93, bump=0.0004),
    "lining": dict(scan="Fabric030", tile=0.10, tint=(74, 32, 30), detail=0.9, rough=0.70, bump=0.0002),
    "shirt": dict(scan="Fabric030", tile=0.08, tint=(184, 178, 164), detail=0.7, rough=0.90, bump=0.0002),
    "leather": dict(scan="Leather026", tile=0.13, tint=(62, 40, 28), detail=0.5, rough=0.52, rvar=0.7, bump=0.0002),
    "white": dict(scan="Porcelain001", tile=0.2, tint=(206, 200, 188), detail=0.5, rough=0.22, rvar=0.5, bump=0.00004),
    "iris": dict(scan="Metal032", tile=0.02, tint=(74, 104, 112), detail=1.0, rough=0.25, rvar=0.4, bump=0.0),
    "paper": dict(scan="Concrete034", tile=0.3, tint=(178, 168, 142), detail=0.5, rough=0.9, bump=0.0001),
    "cream": dict(scan="PaintedMetal004", tile=0.6, tint=(142, 140, 124), detail=0.14, rough=0.56, rvar=0.5, paint=1, bump=0.00006),
    "handled": dict(scan="PaintedMetal004", tile=0.6, tint=(84, 76, 58), detail=0.3, rough=0.62, rvar=0.5, paint=1, bump=0.00006),
    "green": dict(scan="PaintedMetal004", tile=0.6, tint=(62, 76, 70), detail=0.14, rough=0.56, rvar=0.5, paint=1, bump=0.00006),
}
# the painter counts at most 63 surfaces: the lab's woods and earths go, nothing here is made of them
kit.MATS[:] = [m for m in kit.MATS if m not in SURFACES]
kit.MI.clear()
kit.MI.update({m: i for i, m in enumerate(kit.MATS)})
for _k, _v in NEW.items():
    if _k not in kit.MI:
        kit.MI[_k] = len(kit.MATS)
        kit.MATS.append(_k)
    kit.PALETTE[_k] = _v
assert len(kit.MATS) < 64, len(kit.MATS)

NECK = (.07, 0, 1.16)
EYE = (.1695, .0287, 1.3005)
JAW = (.105, 0, 1.262)
SHOULDER = (.080, -.168, 1.062)
ELBOW = (.105, -.222, .846)
WRIST = (.300, -.196, .841)
HATCH = ((.030, .102), (1.328, 1.376))  # x and z of the open hatch in the left side of her head


# ---- cloth, skin and hair ----
def grid(rows, n=180):
    """A tube of cloth through sections (centre x, z, the way it runs in degrees from straight down, half depth, half width)."""
    A = np.array([(x, z, math.radians(t), a, b) for x, z, t, a, b in rows])
    P = np.vstack([2 * A[0] - A[1], A, 2 * A[-1] - A[-2]])
    out = []
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1:i + 3]
        m = max(2, int(np.hypot(*(p2 - p1)[:2]) / .008))
        for k in range(m):
            t = k / m
            out.append(.5 * ((2 * p1) + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
    out.append(A[-1])
    V = []
    for x, z, t, a, b in out:
        for k in range(n):
            w = 2 * math.pi * k / n
            c, s = math.cos(w), math.sin(w)
            c, s = math.copysign(abs(c) ** .86, c), math.copysign(abs(s) ** .86, s)
            V.append((x + a * c * math.cos(t), b * s, z + a * c * math.sin(t)))
    m = len(out)
    F = [(i * n + k, i * n + (k + 1) % n, (i + 1) * n + (k + 1) % n, (i + 1) * n + k) for i in range(m - 1) for k in range(n)]
    return np.array(V), F, m


COAT = [(.072, 1.150, 0, .058, .062), (.066, 1.128, 0, .072, .105), (.060, 1.104, 0, .088, .160), (.064, 1.060, 0, .104, .177), (.068, 1.020, 0, .112, .168), (.076, .970, 0, .120, .152),
        (.070, .880, 0, .108, .134), (.056, .805, 0, .097, .124), (.058, .735, 0, .112, .150), (.080, .665, 34, .122, .180), (.140, .622, 74, .108, .186),
        (.240, .612, 90, .090, .180), (.350, .610, 90, .083, .172), (.440, .585, 48, .080, .166), (.474, .500, 12, .088, .164), (.480, .360, 0, .100, .172), (.484, .165, 0, .118, .186)]


def sewn(rows, name, slack=1.05, frames=45, pin=lambda v: float(np.clip((v[2] - .90) / .16, 0, 1)) ** .5, seed=3):
    """The tube hung over what is under it by a cloth simulation, so the folds are where the cloth has to go. Kept on disk."""
    keep = f"/tmp/art/{name}_{abs(hash((tuple(rows), slack, frames, seed))) % 10 ** 8}.npy"
    V, F, m = grid(rows)
    if os.path.exists(keep):
        return np.load(keep), F, m
    sc = bpy.context.scene
    B, BF, _ = grid([(x, z, t, max(a - .011, .02), max(b - .011, .02)) for x, z, t, a, b in rows])
    legs = [strand([(.10, s * .085, .640, .076), (.26, s * .088, .625, .068), (.40, s * .088, .615, .058), (.440, s * .088, .560, .052), (.455, s * .088, .36, .050), (.47, s * .088, .12, .044)], 20, 6) for s in (-1, 1)]
    solid = []
    hull = bpy.data.meshes.new("hull")
    top = [i for i, v in enumerate(B) if v[2] > .60 and v[0] < .20]
    flag = np.zeros(len(B), bool)
    flag[top] = True
    hull.from_pydata(B.tolist(), [], [f for f in BF if all(flag[i] for i in f)])
    solid.append(bpy.data.objects.new("hull", hull))
    for k, b in enumerate(legs + [kit.moved(box((.44, .44, .05), .015, 2), T(.10, 0, .515))]):
        me = bpy.data.meshes.new(f"leg{k}")
        b.to_mesh(me)
        solid.append(bpy.data.objects.new(f"leg{k}", me))
    for o in solid:
        sc.collection.objects.link(o)
        o.modifiers.new("c", "COLLISION")
        o.collision.thickness_outer = .004
        o.collision.cloth_friction = 12
    me = bpy.data.meshes.new(name)
    g = np.random.default_rng(seed)
    start = V + g.normal(size=V.shape) * .0006
    me.from_pydata(start.tolist(), [], F)
    o = bpy.data.objects.new(name, me)
    sc.collection.objects.link(o)
    held = o.vertex_groups.new(name="pin")
    for i, v in enumerate(V):
        w = pin(v)
        if w > 0:
            held.add([i], w, "REPLACE")
    c = o.modifiers.new("cloth", "CLOTH")
    s = c.settings
    s.quality, s.mass, s.air_damping = 7, .35, 2
    s.tension_stiffness = s.compression_stiffness = 22
    s.shear_stiffness, s.bending_stiffness = 8, .35
    s.vertex_group_mass = "pin"
    s.shrink_min = s.shrink_max = -(slack - 1)
    c.collision_settings.distance_min = .003
    c.collision_settings.collision_quality = 3
    c.collision_settings.use_self_collision = False
    c.point_cache.frame_end = frames
    for f in range(1, frames + 1):
        sc.frame_set(f)
    done = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    out = np.array([v.co[:] for v in done.vertices])
    for x in solid + [o]:
        bpy.data.objects.remove(x)
    sc.frame_set(1)
    print("SEWN", name, "moved", np.abs(out - V).max(0).round(3), flush=True)
    np.save(keep, out)
    return out, F, m


def sheet(V, F, thick, lone=0):
    """A cloth of some thickness, its open edges rolled."""
    me = bpy.data.meshes.new("s")
    me.from_pydata([tuple(v) for v in V], [], F)
    o = bpy.data.objects.new("s", me)
    bpy.context.scene.collection.objects.link(o)
    d = o.modifiers.new("t", "SOLIDIFY")
    d.thickness, d.offset, d.use_even_offset = thick, -1, False
    bm = bmesh.new()
    bm.from_mesh(o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh())
    bpy.data.objects.remove(o)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if lone:  # nobody sees the inside of it, but for the last faces by the hem
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=bm.faces[len(F):2 * len(F) - lone], context="FACES")
    return bm


def smooth(bm, times=1):
    me = bpy.data.meshes.new("s")
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("s", me)
    bpy.context.scene.collection.objects.link(o)
    d = o.modifiers.new("t", "SUBSURF")
    d.levels = d.render_levels = times
    out = bmesh.new()
    out.from_mesh(o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh())
    bpy.data.objects.remove(o)
    return out


def groove(bm, at, way, where, wide=.0014, deep=.0012):
    """A joint cut across the skin along a plane, wherever `where` holds."""
    way = Vector(way).normalized()
    at = Vector(at)
    for off in (-wide, 0, wide):
        near = [f for f in bm.faces if where(f.calc_center_median()) and any((v.co - at).dot(way) > off for v in f.verts) and any((v.co - at).dot(way) < off for v in f.verts)]
        geom = set(near)
        for f in near:
            geom.update(f.edges)
            geom.update(f.verts)
        bmesh.ops.bisect_plane(bm, geom=list(geom), plane_co=at + way * off, plane_no=way, dist=1e-6)
    bm.normal_update()
    for v in bm.verts:
        if abs((v.co - at).dot(way)) < 1e-5 and where(v.co):
            v.co -= v.normal * deep


def cut_along(bm, at, way, where):
    near = [f for f in bm.faces if where(f.calc_center_median())]
    geom = set(near)
    for f in near:
        geom.update(f.edges)
        geom.update(f.verts)
    bmesh.ops.bisect_plane(bm, geom=list(geom), plane_co=at, plane_no=way, dist=1e-6)


def taken(bm, test):
    """Those faces as a mesh of their own, taken out of the first."""
    out = bm.copy()
    bm.normal_update()
    a = [f.index for f in bm.faces if test(f)]
    bm.faces.index_update()
    pick = {f.index for f in bm.faces if test(f)}
    out.faces.ensure_lookup_table()
    bmesh.ops.delete(out, geom=[f for f in out.faces if f.index not in pick], context="FACES")
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index in pick], context="FACES")
    del a
    return out


def shell(bm, thick):
    me = bpy.data.meshes.new("s")
    bm.to_mesh(me)
    V = [v.co[:] for v in me.vertices]
    F = [tuple(p.vertices) for p in me.polygons]
    bm.free()
    return sheet(V, F, thick)


def ball(r, n=24):
    return lathe([(0, -r)] + [(r * math.cos(a), r * math.sin(a)) for a in np.linspace(-math.pi / 2, math.pi / 2, 15)[1:-1]] + [(0, r)], n)


def button(p, m, r=.0092):
    p.add(lathe([(0, .0035), (r * .35, .0034), (r * .5, .0022), (r * .72, .0024), (r * .86, .0042), (r, .0036), (r * 1.02, .0015), (r * .8, 0)], 20), m, "brass")
    for k in range(4):
        p.add(cyl(r * .10, .0012, .0002, 6), m @ R("z", 45 + 90 * k) @ T(r * .28, 0, .0034), "gun")


def cull(M, names, reach):
    """Take out what nobody can ever see, so the sheet's pixels go to the rest: backs of plates, the insides of closed drawers."""
    whole = bmesh.new()
    for p in M.parts.values():
        me = bpy.data.meshes.new("c")
        p.bm.to_mesh(me)
        whole.from_mesh(me)
    tree = BVHTree.FromBMesh(whole)
    whole.free()
    ways = [Vector(v).normalized() for v in ((1, 0, 0), (1, .5, 0), (1, -.5, 0), (1, 0, .6), (1, 0, -.6), (.4, 1, 0), (.4, -1, 0), (.3, .8, .8), (.3, -.8, .8), (.2, 0, 1), (1, 1, .4), (1, -1, .4), (-.3, 1, .3), (-.3, -1, .3),
                                            (-.8, .5, .3), (-.8, -.5, .3), (1, 1, -.4), (1, -1, -.4), (-.6, 0, .8), (1, .25, .25), (1, -.25, -.25))]
    before = after = 0
    for n in names:
        bm = M.parts[n].bm
        bm.normal_update()
        gone = []
        for f in bm.faces:
            mid = f.calc_center_median()
            spots = [mid] + ([mid.lerp(v.co, .9) for v in f.verts] if f.calc_area() > 1e-5 else [])  # a big plate can peep out from behind a small one
            if not any(f.normal.dot(w) > .02 and tree.ray_cast(q + f.normal * .0004, w, reach)[0] is None for q in spots for w in ways):
                gone.append(f)
        before += len(bm.faces)
        bmesh.ops.delete(bm, geom=gone, context="FACES")
        after += len(bm.faces)
    print("CULL", M.name, before, after, flush=True)


# ---- her ----
def head(M, H):
    p = M.part("Head", NECK)
    pts, faces = H.mesh("body", H.P[:, 2] > 1.085)
    bm = bmesh.new()
    vs = [bm.verts.new(v) for v in pts]
    for f in faces:
        bm.faces.new([vs[i] for i in f])
    # only the neck and head: the shoulders are under the coat
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if (abs(v.co.y) > .062 and v.co.z < 1.20) or v.co.z < 1.10 + max(0, .09 - v.co.x) * .0], context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm = smooth(bm)
    solid = BVHTree.FromBMesh(bm)
    # the jaw, hung like a puppet's: straight cuts down from the corners of the mouth
    w = .0305
    lip = 1.2452
    low = lambda c: c.z < lip + .012 and c.x > .10
    for s in (-1, 1):
        cut_along(bm, (.19, s * w, 1.24), Vector((.10, s, .16)).normalized(), low)
    cut_along(bm, (.19, 0, lip), (0, 0, 1), lambda c: abs(c.y) < w + .004 and c.x > .14)
    cut_along(bm, (.128, 0, 1.2), (1, 0, .35), lambda c: c.z < 1.225 and abs(c.y) < w + .02)
    side = [(Vector((.19, s * w, 1.24)), Vector((.10, s, .16)).normalized()) for s in (-1, 1)]

    def in_jaw(f):
        c = f.calc_center_median()
        return c.z < lip and all((c - a).dot(n) < 0 for a, n in side) and (c - Vector((.128, 0, 1.2))).dot(Vector((1, 0, .35))) > 0 and c.x > .10
    # the hatch
    (x0, x1), (z0, z1) = HATCH
    here = lambda c: c.y > .03 and x0 - .03 < c.x < x1 + .03 and z0 - .03 < c.z < z1 + .03
    for at, n in (((x0, 0, 0), (1, 0, 0)), ((x1, 0, 0), (1, 0, 0)), ((0, 0, z0), (0, 0, 1)), ((0, 0, z1), (0, 0, 1))):
        cut_along(bm, at, n, here)
    door = taken(bm, lambda f: (lambda c: c.y > .03 and x0 < c.x < x1 and z0 < c.z < z1)(f.calc_center_median()))
    jaw = taken(bm, in_jaw)
    # joints of the face plate: down in front of the ears, and across the brow under the hair
    groove(bm, (.118, 0, 1.3), (1, 0, .10), lambda c: abs(c.y) > .036 and 1.195 < c.z < 1.375 and c.x > .09)
    groove(bm, (0, 0, 1.352), (-.18, 0, 1), lambda c: c.x > .115 and c.z > 1.33)
    p.add(shell(bm, .0022), None, "skin")
    # behind the lips: a dark mouth, upper teeth
    p.add(kit.moved(box((.040, .052, .030), .010, 2), T(.165, 0, 1.258)), None, "rubber")
    for k in range(-5, 6):
        a = k * .155
        for z, part_, t in ((1.2495, p, .0085),):
            part_.add(box((.0035, .0052 if abs(k) > 1 else .0064, t), .0012, 2), T(.176 - .021 + .0225 * math.cos(a) * 1.0 + .0, .0262 * math.sin(a), z) @ R("z", math.degrees(a) * .9), "white")
    # eyes sit in dark cups; lids are her skin's own
    for s in (-1, 1):
        p.add(lathe([(.0178, -.002), (.0186, -.012), (.012, -.021), (0, -.024)], 22), T(EYE[0] - .001, s * EYE[1], EYE[2]) @ AX["x"], "rubber")
        # brows: short hairs laid outwards, going thin at the end
        g = random.Random(11 + s)
        for k in range(58):
            t = k / 63
            y = .0125 + .037 * t
            z = 1.3225 + .0105 * math.sin(min(1, t * 1.25) * 1.9) - .006 * t + g.uniform(-.0022, .0022) * (1 - .6 * t)
            hit = solid.ray_cast(Vector((.30, s * y, z)), Vector((-1, 0, 0)))
            if hit[0] is None:
                continue
            q = hit[0] + hit[1] * .0004
            d = Vector((-.10 - .5 * t, s * 1, (.75 - 1.25 * t) + g.uniform(-.2, .2))).normalized() * g.uniform(.0065, .0095)
            e = q + d
            hit = solid.find_nearest(e)
            e = hit[0] + hit[1] * .0006
            p.add(strand([(*q, .00030), (*(q.lerp(e, .5) + hit[1] * .0007), .00027), (*e, .0001)], 4, 2), None, "hair")
    for s in (-1, 1):  # upper lashes, short and painted-looking
        for k in range(24):
            t = k / 23
            y = .0165 + .0265 * t
            z = EYE[2] + .0062 * math.sin(math.pi * (.10 + .80 * t)) - .0028
            hit = solid.ray_cast(Vector((.30, s * y, z)), Vector((-1, 0, 0)))
            if hit[0] is None or hit[0].x < .150:
                continue
            q = Vector((max(hit[0].x, EYE[0] + math.sqrt(max(0, .0155 ** 2 - (y - EYE[1]) ** 2)) * .86) + .0004, s * y, z))
            e = Vector((.0040, s * (-.0010 + .0024 * t), .0026))
            p.add(strand([(*q, .00034), (*(q + e * .6 + Vector((0, 0, -.0006))), .00026), (*(q + e), .00008)], 4, 2), None, "hair")
    hatch(p, door, solid)
    hair(p, solid)
    # the joint under the jaw line and what is seen of the neck above the collar: two steel rings under a silicone skin
    p.add(lathe([(.046, -.004), (.0485, -.003), (.0485, .003), (.046, .004)], 40), T(.071, 0, 1.166) @ R("y", 16) @ kit.S(1.0, .98, 1), "steel")

    j = M.part("Jaw", JAW, "Head")
    j.add(shell(jaw, .0026), None, "skin")
    j.add(kit.moved(box((.036, .046, .010), .004, 2), T(.166, 0, 1.2345)), None, "rubber")
    for k in range(-5, 6):
        a = k * .155
        j.add(box((.0032, .0050, .0075), .0011, 2), T(.1535 + .0215 * math.cos(a), .0245 * math.sin(a), 1.2395) @ R("z", math.degrees(a) * .9), "white")
    for s in (-1, 1):  # the rods that work it
        j.add(tube([(.150, s * .024, 1.226), (.128, s * .030, 1.236), (JAW[0], s * .036, JAW[2])], .0022, 8, 4), None, "steel")
    for name, s in (("EyeL", 1), ("EyeR", -1)):
        e = M.part(name, (EYE[0], s * EYE[1], EYE[2]), "Head")
        eyeball(e, T(EYE[0], s * EYE[1], EYE[2]) @ AX["x"])
    return p


def eyeball(e, m, r=.0152):
    a = lambda d: math.radians(d)
    e.add(lathe([(0, -r)] + [(r * math.sin(a(t)), r * math.cos(a(t))) for t in range(170, 25, -8)] + [(r * math.sin(a(25)), r * math.cos(a(25)))], 32), m, "white")
    rim = [(r * math.sin(a(t)), r * math.cos(a(t)) + u) for t, u in ((25.5, 0), (24.5, .0003), (23.5, .0001))]
    e.add(lathe(rim, 32), m, "gun")
    # an iris of 30 blades going down into the pupil, like a camera's
    for k in range(30):
        b = bmesh.new()
        t0, t1 = 2 * math.pi * k / 30, 2 * math.pi * (k + .96) / 30
        q0, q1, z0, z1 = r * math.sin(a(23.5)), r * .155, r * math.cos(a(23.5)) + .0001, r * math.cos(a(23.5)) - .0007
        tw = .30
        v = [b.verts.new(c) for c in ((q0 * math.cos(t0), q0 * math.sin(t0), z0), (q0 * math.cos(t1), q0 * math.sin(t1), z0 - .0002),
                                      (q1 * math.cos(t1 + tw), q1 * math.sin(t1 + tw), z1 - .0002), (q1 * math.cos(t0 + tw), q1 * math.sin(t0 + tw), z1))]
        b.faces.new(v)
        e.add(b, m, "iris")
    e.add(cyl(r * .20, .0004, 0, 20), m @ T(0, 0, r * math.cos(a(23.5)) - .0011), "glass")


def hatch(p, door, solid):
    (x0, x1), (z0, z1) = HATCH
    cx, cz = (x0 + x1) / 2, (z0 + z1) / 2

    def y_at(x, z):
        hit = solid.ray_cast(Vector((x, .3, z)), Vector((0, -1, 0)))[0]
        return hit.y if hit is not None else .03
    # a steel rim that follows the skull
    ring = [(x0, z0), (cx, z0), (x1, z0), (x1, cz), (x1, z1), (cx, z1), (x0, z1), (x0, cz)]
    path = []
    for (a, b), (c, d) in zip(ring, ring[1:] + ring[:1]):
        for k in range(5):
            x, z = a + (c - a) * k / 5, b + (d - b) * k / 5
            path.append((x, y_at(x, z) + .0004, z))
    path.append(path[0])
    p.add(tube(path, .0030, 8, 2), None, "steel")
    p.add(tube([(x, y - .0035, z) for x, y, z in path], .0024, 8, 2), None, "gun")
    # the box behind it: 5 rows of 7 places, most of them empty
    back = min(y_at(x, z) for x, z in ring) - .030
    deep = .030
    for x in (x0 + .0015, x1 - .0015):
        p.add(box((.003, deep, z1 - z0), .0006, 1), T(x, back + deep / 2, cz), "gun")
    for z in (z0 + .0015, z1 - .0015):
        p.add(box((x1 - x0, deep, .003), .0006, 1), T(cx, back + deep / 2, z), "gun")
    p.add(box((x1 - x0, .003, z1 - z0), .0006, 1), T(cx, back, cz), "frame")
    g = random.Random(8)
    rows, cols = 4, 7
    left = {(0, 1), (1, 5), (2, 2), (3, 6), (3, 5)}
    for i in range(rows):
        z = z0 + .0075 + (z1 - z0 - .015) * (i + .5) / rows
        if i:
            zz = z0 + .0075 + (z1 - z0 - .015) * i / rows
            p.add(box((x1 - x0 - .006, .017, .0011), .0003, 1), T(cx, back + .0095, zz), "steel")
        for j in range(cols):
            x = x0 + .006 + (x1 - x0 - .012) * (j + .5) / cols
            for q in (-1, 1):  # card guides
                p.add(box((.0009, .015, .0095), .0002, 1), T(x + q * .0036, back + .0085, z), "polymer")
            p.add(box((.0040, .0016, .0085), .0002, 1), T(x, back + .0022, z), "brass")
            for t in range(4):
                p.add(box((.0030, .0008, .0008), 0, 1), T(x, back + .0034, z - .003 + t * .002), "gun")
            if (i, j) in left:
                out = g.uniform(0, .006)
                p.add(box((.0042, .020, .0090), .0006, 1), T(x, back + .0125 + out, z), "green" if (i + j) % 2 else "white")
                p.add(box((.0030, .0010, .0030), .0003, 1), T(x, back + .0228 + out, z + .002), "brass")
            elif g.random() < .22:  # a stub of what was pulled out
                a = Vector((x, back + .004, z))
                b = a + Vector((g.uniform(-.004, .004), g.uniform(.014, .026), g.uniform(-.012, .002)))
                p.add(tube([a, a.lerp(b, .5) + Vector((0, .003, .003)), b], .0006, 5, 4), None, g.choice(("cable", "brass", "lining")))
    # torn ribbons that hang out of it over the ear
    for k in range(5):
        x = x0 + .012 + k * .0105
        a = Vector((x, back + .010, z0 + .006))
        rim_y = y_at(x, z0)
        q = [a, Vector((x, rim_y - .004, z0 + .006)), Vector((x + .001, rim_y + .0052, z0 - .001)), Vector((x + .002 + g.uniform(-.003, .003), y_at(x, z0 - .02) + .006, z0 - .018 - g.uniform(0, .010)))]
        p.add(tube(q, .0009, 6, 5), None, ("cable", "lining", "brass", "cable", "white")[k])
        p.add(cyl(.0006, .004, 0, 6), frame(q[-1], q[-1] - q[-2], (0, 1, 0)), "brass")
    # the piece of her head that belongs there, open on its hinge like a cupboard: hair outside, pressed steel inside
    at = Vector((x0, y_at(x0, cz) + .002, cz))
    swing = T(*at) @ R("z", 97) @ T(*-at)
    inner = door.copy()
    middle = Vector((cx, y_at(cx, cz), cz))
    for v in inner.verts:
        v.co = middle + (v.co - middle) * .93 + Vector((0, -.0030, 0))
    p.add(shell(door, .0024), swing, "hair")
    p.add(shell(inner, .0014), swing, "steel")
    for k in range(3):
        z = z0 + (z1 - z0) * (.25 + .25 * k)
        p.add(tube([(x, y_at(x, z) - .0052, z) for x in np.linspace(x0 + .008, x1 - .008, 7)], .0018, 6, 2), swing, "steel")
    for k in range(15):
        z = z0 + .002 + (z1 - z0 - .004) * k / 14
        p.add(strand([(x, y_at(x, z + (x - x0) * .10 - .003) + .0026, z + (x - x0) * .10 - .003, .0026 * min(1, (x1 - x) / .012 + .15)) for x in np.linspace(x1 - .001, x0 + .001, 9)], 7, 2, squash=.6), swing, "hair")
    for z in (z0 + .010, z1 - .010):
        p.add(cyl(.0026, .010, .0004, 12), T(x0, y_at(x0, z) + .003, z), "steel")


def hair(p, solid):
    """Put up: locks laid back from the hairline over the skull to a knot, and none of them across the hatch."""
    g = random.Random(4)
    (x0, x1), (z0, z1) = HATCH
    knot = Vector((-.046, 0, 1.388))
    mid = Vector((.055, 0, 1.325))

    def on(v, lift):
        d = (v - mid).normalized()
        hit = solid.ray_cast(mid + d * .3, -d)
        return hit[0] + hit[1] * lift if hit[0] is not None else mid + d * .09
    knot = on(knot, .010)
    # the hairline from under the right ear over the forehead to under the left
    line = [(.052, -.075, 1.262), (.070, -.077, 1.314), (.106, -.073, 1.318), (.119, -.068, 1.330), (.136, -.060, 1.344), (.156, -.044, 1.358), (.169, -.022, 1.367), (.172, 0, 1.364),
            (.169, .022, 1.367), (.156, .044, 1.358), (.136, .060, 1.344), (.119, .068, 1.330), (.106, .073, 1.318), (.070, .077, 1.314), (.052, .075, 1.262)]
    L = curve(line, 8)
    # a close cap of hair under the locks
    bm = bmesh.new()
    rows = []
    for i, a in enumerate(L):
        a = Vector(a)
        rows.append([bm.verts.new(on(a.lerp(knot, t) if 0 < t < 1 else (a if t == 0 else knot), .0022)) for t in np.linspace(0, .97, 22)])
    for r0, r1 in zip(rows, rows[1:]):
        for a, b, c, d in zip(r0, r0[1:], r1[1:], r1):
            bm.faces.new((a, b, c, d))
    for at, n in (((x0 - .001, 0, 0), (1, 0, 0)), ((x1 + .001, 0, 0), (1, 0, 0)), ((0, 0, z0 - .001), (0, 0, 1)), ((0, 0, z1 + .001), (0, 0, 1))):
        cut_along(bm, at, n, lambda c: c.y > .03)
    taken(bm, lambda f: (lambda c: c.y > .03 and x0 - .001 < c.x < x1 + .001 and z0 - .001 < c.z < z1 + .001)(f.calc_center_median()))
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(shell(bm, .002), None, "hair")
    # the nape: short locks brought up from the neck
    starts = [Vector(a) for a in L[::1]] + [Vector((.04 - .085 * math.sin(math.pi * k / 23), .072 * math.cos(math.pi * k / 23), 1.262 - .010 * math.sin(math.pi * k / 23))) for k in range(24)]
    for i, a in enumerate(starts * 4):
        second = i >= 2 * len(starts)
        a = a + Vector((g.uniform(-.003, .003), g.uniform(-.003, .003), g.uniform(-.002, .002)))
        if second:
            a = a.lerp(knot, g.uniform(.12, .35))
        end = knot + Vector((g.uniform(-.004, .010), g.uniform(-.020, .020), g.uniform(-.018, .018)))
        sag = g.uniform(-.006, .006)
        pts, n = [], 9
        for k in range(n):
            t = k / (n - 1)
            q = a.lerp(end, t) + Vector((0, sag * math.sin(math.pi * t), sag * math.sin(math.pi * t)))
            q = on(q, (.0028 + (.0022 if second else 0)) + .0085 * math.sin(math.pi * min(1, t * 1.05)))
            if q.y > .03 and x0 - .006 < q.x < x1 + .006 and z0 - .007 < q.z < z1 + .007:
                break
            pts.append((*q, (.0027 if not second else .0021) * (.35 + .65 * math.sin(math.pi * min(.5, .12 + t))) * g.uniform(.85, 1.15)))
        if len(pts) > 2:
            if len(pts) < n:
                pts[-1] = (*pts[-1][:3], .0008)
            p.add(strand(pts, 6, 3, squash=.62), None, "hair")
    # the knot: strands wound round each other, two pins through it
    for s in range(9):
        pts = []
        for k in range(15):
            t = k / 14
            a = 2 * math.pi * (s / 9 + t * 1.15)
            b = .7 * math.pi * (t - .5) + s * .7
            r = .0195 + .004 * math.sin(3 * a + s)
            pts.append((knot.x - .016 + .012 * math.sin(b) - .006 * math.cos(b), knot.y + r * math.cos(a), knot.z + r * math.sin(a), .0068 * (.6 + .4 * math.sin(math.pi * t))))
        p.add(strand(pts, 8, 3, squash=.8), None, "hair")
    p.add(kit.moved(ball(.019, 18), T(*(knot + Vector((-.014, 0, 0)))) @ kit.S(.8, 1, 1)), None, "hair")
    for a in (28, -35):
        p.add(tube([knot + Vector((-.020, .046 * math.cos(math.radians(a)) * s, .046 * math.sin(math.radians(a)) * s)) for s in (-1, 0, 1)], .0014, 8, 3), None, "brass")
    # and what has come loose
    for k in range(26):
        a = Vector(L[g.randrange(len(L))]).lerp(knot, g.uniform(0, .7))
        d = (a - mid).normalized()
        b = a + Vector((g.uniform(-.02, .015), g.uniform(-.014, .014), g.uniform(-.035, .014)))
        q0, q1, q2 = on(a, .003), on(a.lerp(b, .5), g.uniform(.008, .013)), on(b, g.uniform(.005, .014))
        if min((q - Vector((.066, .075, 1.37))).length for q in (q0, q1, q2)) < .045 or q2.x > .16:
            continue
        p.add(strand([(*q0, .0005), (*q1, .00045), (*q2, .00015)], 4, 5), None, "hair")
        del d


def forearm(p, H, wrist, elbow, side):
    """Her left forearm and hand laid the way asked (the right one is its mirror image): silicone worn through at the elbow end."""
    w = H.weight(lambda b: b.endswith(".L") and b.startswith(("lowerarm", "wrist", "finger", "metacarpal")))
    flat = H.P.copy()
    for f in range(1, 6):  # the fingers rest half closed: the far joints turn first, so each carries what is beyond it
        for k, deg in ((3, 14), (2, 26 if f > 1 else 12), (1, 16 + 3 * f if f > 1 else 6)):
            at = np.array(H.joint(f"l-finger-{f}-{k}"))
            tip = np.array(H.joint(f"l-finger-{f}-{k + 1}")) - at
            side_ = np.array(H.joint("l-finger-2-1") - H.joint("l-finger-5-1"))
            tip, side_ = tip / np.linalg.norm(tip), side_ / np.linalg.norm(side_)
            axis = Vector(side_ - tip * side_.dot(tip)).normalized()
            turn = np.array(Matrix.Rotation(math.radians(-deg), 3, axis))
            held = H.weight(lambda b, f=f, k=k: b in [f"finger{f}-{q}.L" for q in range(k, 4)])[:, None]
            H.P += held * ((H.P - at) @ turn.T + at - H.P)
    V, F = H.mesh("body", w > .35)
    V = [tuple(v) for v in V]
    H.P[:] = flat
    E, W0 = H.joint("l-elbow"), H.joint("l-hand")
    i1, l1 = H.joint("l-finger-2-1"), H.joint("l-finger-5-1")
    a = Vector(W0 - E).normalized()
    s = Vector(i1 - l1)
    s = (s - a * s.dot(a)).normalized()
    old = Matrix((a, s, a.cross(s))).transposed()
    el, wr = Vector((elbow[0], abs(elbow[1]), elbow[2])), Vector((wrist[0], abs(wrist[1]), wrist[2]))
    a2 = (wr - el).normalized()
    s2 = Vector((0, -.92, .38))
    s2 = (s2 - a2 * s2.dot(a2)).normalized()
    new = Matrix((a2, s2, a2.cross(s2))).transposed()
    turn = new @ old.transposed()
    size = (wr - el).length / Vector(W0 - E).length
    m = T(*el) @ turn.to_4x4() @ kit.S(size, size, size) @ T(*[-c for c in E])
    bm = bmesh.new()
    vs = [bm.verts.new(m @ Vector(v)) for v in V]
    for f in F:
        bm.faces.new([vs[i] for i in f])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm = smooth(bm)
    along = lambda c: (c - el).dot(a2)
    for d in (.030,):
        cut_along(bm, el + a2 * d, a2, lambda c: along(c) < .08)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if along(v.co) < .030 - 1e-5], context="VERTS")
    long = (wr - el).length
    groove(bm, el + a2 * (long - .012), a2, lambda c: along(c) > long - .05, .0009, .0016)
    groove(bm, el + a2 * (long * .52), a2, lambda c: along(c) < long * .8, .0009, .0016)
    flip = Matrix() if side > 0 else kit.MIRROR
    p.add(shell(bm, .0022), flip, "skin")
    q = lambda v: flip @ v
    # what is under the skin near the elbow: two bones, a ram, cables
    up = a2.cross(s2).normalized()
    for y in (-1, 1):
        p.add(strand([(*q(el + a2 * .004 + s2 * y * .012), .0062), (*q(el + a2 * .03 + s2 * y * .014), .0050), (*q(el + a2 * .07 + s2 * y * .013), .0050)], 10, 3), None, "alloy")
    p.add(tube([q(el + a2 * u + up * .014) for u in (.0, .03, .07)], .0032, 10, 2), None, "steel")
    for k in range(4):
        p.add(tube([q(el - a2 * .004 + up * (.018 - .004 * k) + s2 * (.018 - .010 * k)), q(el + a2 * .02 + up * .020 + s2 * (.016 - .010 * k)), q(el + a2 * .06 + up * .012 + s2 * (.013 - .008 * k))], .0016, 6, 4), None, ("cable", "lining", "cable", "brass")[k])
    p.add(lathe([(.0285, -.0022), (.0315, -.0018), (.0320, .0018), (.0290, .0026)], 28), flip @ frame(el + a2 * .031, a2, s2), "steel")
    p.add(lathe([(0, -.022), (.0165, -.022), (.0175, -.020), (.0175, .020), (.0165, .022), (0, .022)], 28), flip @ frame(el, s2, a2), "gun")
    for y in (-1, 1):
        p.add(lathe([(.0155, 0), (.0150, .0018), (.0060, .0022), (.0050, .0010), (0, .0010)], 24), flip @ frame(el + s2 * y * .022, s2 * y, a2), "brass")


def upper(p, a, b, seed):
    """A sleeve from the shoulder to just above the elbow, turned back twice, and the bare joint it stops at."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    long = (b - a).length
    n, m = 64, 60
    f = frame(a, d, (1, 0, 0))
    V = []
    for i in range(m):
        t = i / (m - 1)
        s = -.040 + t * (long + .040 - .034)
        r = .055 * math.sqrt(max(0, 1 - ((s - .010) / .051) ** 2)) if s < .010 else .055 - .005 * min(1, (s - .010) / .10)
        for k in range(n):
            w = 2 * math.pi * k / n
            v = Vector((math.cos(w) * 2.2, math.sin(w) * 2.2, s * 26 + 1.2 * math.sin(w + seed)))
            fold = noise.noise(v + Vector((seed, 0, 0))) * .0052 * min(1, max(0, (s + .02) / .05))
            slack = (1 - abs(2 * noise.noise(Vector((w * .7, s * 34 + math.sin(w * 2 + seed) * .8, seed))) - 0) ) * .0022 * min(1, max(0, t * 1.4))
            q = max(r + fold + slack, .001)
            V.append(f @ Vector((q * math.cos(w), q * math.sin(w), s)))
    F = [(i * n + k, i * n + (k + 1) % n, (i + 1) * n + (k + 1) % n, (i + 1) * n + k) for i in range(m - 1) for k in range(n)]
    p.add(sheet(V, F, .0022), None, "wool")
    # turned back: the red lining shows
    for z, r, w, mat in ((long - .046, .0535, .020, "lining"), (long - .038, .0515, .010, "wool")):
        ring = []
        for u, v in ((0, 0), (.0028, .001), (.0038, .5), (.0028, .999), (0, 1), (-.004, .8), (-.004, .2)):
            ring.append((r + u, (v - .5) * w))
        bm = lathe(ring + [ring[0]], 56)
        for vert in bm.verts:
            an = math.atan2(vert.co.y, vert.co.x)
            k = 1 + .035 * noise.noise(Vector((math.cos(an) * 2, math.sin(an) * 2, z * 40 + seed)))
            vert.co.x *= k
            vert.co.y *= k
            vert.co.z += .003 * math.sin(an * 2 + seed)
        p.add(bm, f @ T(0, 0, z), mat)
    p.add(strand([(*(a + d * .05), .020), (*(a + d * (long - .05)), .0185), (*(b - d * .016), .0160)], 16, 4), None, "frame")
    side = Vector((0, 1 if a.y > 0 else -1, 0))
    for y in (-1, 1):  # the fork that holds the elbow
        o = side * y * .0275
        p.add(strand([(*(b - d * .055 + o * .7), .0062), (*(b - d * .022 + o), .0070), (*(b + o), .0085)], 12, 3, squash=.55), None, "alloy")


def figure():
    M = kit.Model("OrdoFigure")
    M.palette = dict(NEW)
    M.info_mud, M.lift = 0.02, 0.0
    M.muzzles, M.fx, M.hits, M.layered, M.wear = [], {}, 0, True, .06
    M.focus = {"Head": 1.9, "Jaw": 1.9, "EyeL": 2.6, "EyeR": 2.6}
    H = Human((.043, 0, .627))
    p = M.part("Body")
    V, F, rows = sewn(COAT, "coat")
    n = 180
    # the overlap of the front: her left side lies over her right, a hand's breadth across, with a stitched edge
    Q = V.copy()
    C = np.repeat(V.reshape(rows, n, 3).mean(1), n, 0)
    N = V - C
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-6)
    k = np.tile(np.arange(n), rows)
    r = np.repeat(np.arange(rows), n)
    edge = n - 9  # a little to her right of the middle
    off = (k - edge) % n
    lift = np.where(off < 40, .0042 * np.clip((40 - off) / 12, 0, 1), 0)
    stitch = np.where((off == 2), -.0011, 0)
    Q += N * (lift + stitch)[:, None]
    p.add(sheet(Q, F, .0036, 18 * n), None, "wool")
    # two rows of brass, down to the lap
    J = Q.reshape(rows, n, 3)
    zs = V.reshape(rows, n, 3)[:, 0, 2]
    for z in (1.085, 1.030, .972, .914, .856, .752):
        i = int(np.argmin(np.where(np.arange(rows) < rows * .5, np.abs(zs - z), 9)))
        for col in (n - 5, 13):
            c = Vector(J[i, col])
            du, dv = Vector(J[i, (col + 2) % n] - J[i, col - 2]), Vector(J[min(i + 2, rows - 1), col] - J[i - 2, col])
            nn = du.cross(dv).normalized()
            if nn.dot(Vector(N[i * n + col % n])) < 0:
                nn = -nn
            button(p, frame(c + nn * .0008, nn, (0, 0, 1)))
    # a belt of its own cloth with a brass buckle
    i = int(np.argmin(np.abs(zs - .806)))
    belt = []
    for q, u in ((i - 2, .0062), (i - 1, .0074), (i + 1, .0074), (i + 2, .0062)):
        belt.append(np.array([J[q, c] + N[q * n + c] * u for c in range(n)]))
    BV = np.concatenate(belt)
    BF = [(a * n + c, a * n + (c + 1) % n, (a + 1) * n + (c + 1) % n, (a + 1) * n + c) for a in range(3) for c in range(n)]
    p.add(sheet(BV, BF, .0030), None, "leather")
    c = Vector(J[i, 2]) + Vector((.0095, 0, 0))
    for y, z, sx, sz in ((-.021, 0, .004, .040), (.021, 0, .004, .040), (0, .019, .046, .004), (0, -.019, .046, .004), (0, 0, .003, .036)):
        p.add(box((.004, sx, sz), .0014, 2), T(c.x, c.y + y, c.z + z), "brass")
    # the high collar, open at the throat, lined
    rings, m = [], 44
    for z, r, lean in ((1.128, .066, 0), (1.146, .064, .002), (1.166, .0625, .005), (1.186, .0635, .009), (1.194, .0655, .012)):
        row = []
        for q in range(m):
            w = math.radians(24) + (2 * math.pi - math.radians(48)) * q / (m - 1)
            dip = .016 * max(0, math.cos(w)) ** 6
            row.append((.066 + lean + r * .96 * math.cos(w), r * math.sin(w) * 1.02, z - dip * (z - 1.128) / .066))
        rings.append(row)
    CV = [v for row in rings for v in row]
    CF = [(a * m + q, a * m + q + 1, (a + 1) * m + q + 1, (a + 1) * m + q) for a in range(4) for q in range(m - 1)]
    p.add(sheet(CV, CF, -.0042), None, "wool")
    p.add(sheet([(.066 + (x - .066) * .945, y * .945, z + .0012) for x, y, z in CV], CF, .0012), None, "lining")
    p.add(tube([Vector(v) + Vector((0, 0, .0006)) for v in rings[-1]], .0015, 6, 1), None, "wool")
    for s in (-1, 1):  # collar studs
        w = math.radians(33) * s
        button(p, frame((.066 + .003 + .064 * .96 * math.cos(w) + .004, .064 * math.sin(w) * 1.05, 1.150), (math.cos(w), math.sin(w), 0), (0, 0, 1)), .0065)
    # a shirt band and the base of the neck inside it
    p.add(lathe([(.0555, -.02), (.0560, .022), (.0548, .024), (.0535, .022), (.0535, -.02)], 44), T(.068, 0, 1.142) @ R("y", 8), "shirt")
    p.add(lathe([(.0530, -.03), (.0520, .008), (.044, .014), (0, .014)], 36), T(.068, 0, 1.142) @ R("y", 8), "rubber")
    # the plug behind her collar and the loom that goes back to the cabinet
    port = Vector((.000, 0, 1.128))
    p.add(box((.026, .074, .050), .006, 3), T(port.x - .010, 0, port.z), "frame")
    p.add(box((.010, .062, .038), .004, 2), T(port.x - .026, 0, port.z), "brass")
    for y in (-.031, .031):
        for z in (-.019, .019):
            p.bolt(T(port.x - .0235, y, port.z + z) @ AX["-x"], .0034, .003, "steel")
    g = random.Random(6)
    for k in range(11):
        y, z = ((k % 4) - 1.5) * .0135, (k // 4 - 1) * .0125
        r = .0052 if k % 3 else .0066
        a = Vector((port.x - .028, y, port.z + z))
        b = Vector((-.262, y * 3.4 + g.uniform(-.01, .01), 1.045 + z * 2.2 + g.uniform(-.01, .01)))
        s = g.uniform(.05, .10)
        p.add(tube([a, a + Vector((-.035, 0, -.002)), a.lerp(b, .5) + Vector((0, g.uniform(-.014, .014), -s)), b + Vector((.03, 0, .004)), b], r, 9, 8, .007 if k % 3 == 0 else 0), None, ("rubber", "cable", "lining", "cable", "rubber")[k % 5])
        p.add(cyl(r * 1.45, .014, .001, 12), T(a.x - .004, a.y, a.z) @ AX["x"], "steel" if k % 2 else "brass")
        p.add(cyl(r * 1.6, .018, .001, 6), T(b.x + .006, b.y, b.z) @ AX["x"], "steel")
    # shoes on the foot plate
    for s in (-1, 1):
        shoe(p, s)
    # her left arm lies on the chair and is part of the body
    left = lambda v: (v[0], -v[1], v[2])
    upper(p, left(SHOULDER), left(ELBOW), 2.0)
    forearm(p, H, left(WRIST), left(ELBOW), 1)
    a = M.part("ArmR", SHOULDER)
    upper(a, SHOULDER, ELBOW, 5.0)
    f = M.part("ForearmR", ELBOW, "ArmR")
    forearm(f, H, WRIST, ELBOW, -1)
    head(M, H)
    lips = lambda P, N, noise_, step: np.zeros(len(P))

    def mouth(P, N, noise_, step):
        x, y, z = -P[:, 1], P[:, 0], P[:, 2]
        w = np.clip(np.abs(y) / .0240, 0, 1)
        top, low = 1.2508 - .0050 * w ** 1.4, 1.2378 + .0068 * w ** 2
        inside = np.minimum(top - z, z - low)
        return step(inside, -.0008, .0010) * (w < 1) * (x > .172) * .55
    del lips

    def flush(P, N, noise_, step):
        """What a painter would put on a doll: a little red on cheeks, nose and ears, worn off in places."""
        x, y, z = -P[:, 1], P[:, 0], P[:, 2]
        cheek = np.exp(-(((np.abs(y) - .044) / .017) ** 2 + ((z - 1.268) / .016) ** 2)) * (x > .12)
        ears = (np.abs(y) > .076) * .35 * (z > 1.2)
        lid = np.exp(-(((np.abs(y) - .029) / .020) ** 2 + ((z - 1.300) / .013) ** 2)) * (x > .14) * .35
        hands = (z < 1.0) * step(noise_(.03, 3), .5, .8) * .25
        return np.clip(.34 * cheek + ears + lid + hands, 0, .6) * (.55 + .9 * noise_(.012, 1))
    M.soft = [("skin", "lip", flush), ("skin", "lip", mouth)]
    M.relief = .5
    M.cap = 240000  # a face the camera goes right up to; Nanite draws it
    return M


def shoe(p, s):
    y = s * .092
    secs = [(.418, .022, .118, .160), (.430, .031, .108, .196), (.462, .035, .106, .215), (.50, .034, .106, .190), (.55, .038, .105, .160), (.61, .042, .105, .144), (.66, .036, .106, .134), (.682, .020, .110, .124)]
    p.add(kit.loft([(x, w, a, b) for x, w, a, b in secs], 26, 2.3), T(0, y, 0), "leather")
    p.add(kit.loft([(x, w + .003, .0975, .108) for x, w, _, _ in secs], 26, 3.0), T(0, y, 0), "rubber")
    p.add(box((.050, .058, .022), .004, 2, (.94, .94)), T(.450, y, .098), "leather")
    for k in range(5):
        x = .505 + k * .017
        z = .190 - k * .0088
        p.add(tube([(x, y - .015, z - .002), (x + .003, y, z + .004), (x, y + .015, z - .002)], .0016, 6, 4), None, "cable")


# ---- the cabinet and the chair ----
def label(p, at, w, h, g, mat="paper"):
    """A brass frame with a card in it, the card a little crooked."""
    x, y, z = at
    p.add(box((.0024, w, h), .0005, 1), T(x + .0008, y, z) @ R("x", g.uniform(-1.6, 1.6)), mat)
    for a, b, c, d in ((0, h / 2, w + .006, .0030), (0, -h / 2, w + .006, .0030), (w / 2 + .0015, 0, .0030, h + .003), (-w / 2 - .0015, 0, .0030, h + .003)):
        p.add(box((.0034, c, d), .0008, 1), T(x + .0014, y + a, z + b), "brass")
    for k in range(g.choice((1, 2, 2, 3))):  # what is written on it
        p.add(box((.0004, w * g.uniform(.45, .85), h * .07), 0, 1), T(x + .0022, y + g.uniform(-.03, .03) * w, z + h * (.24 - .22 * k)), "gun")


PULLS = []  # where hands went for a hundred years: the paint is greasy there


def drawer(p, y, z, w, h, g, x=-.292):
    """One of the hundreds of little steel drawers, front face at x."""
    state = g.random()
    out = 0 if state < .80 else g.uniform(.012, .10)
    if state > .95:  # gone: a black hole with runners
        p.add(box((.004, w, h), .001, 1), T(x - .10, y, z), "gun")
        for s in (-1, 1):
            p.add(box((.10, .003, h), .0008, 1), T(x - .05, y + s * (w / 2 - .0015), z), "gun")
            p.add(box((.09, .006, .003), .0008, 1), T(x - .052, y + s * (w / 2 - .005), z - h * .28), "steel")
        for s in (-1, 1):
            p.add(box((.10, w, .003), .0008, 1), T(x - .05, y, z + s * (h / 2 - .0015)), "gun")
        return
    p.add(box((.010, w - .005, h - .005), .0022, 2), T(x + out, y, z), "cream" if g.random() < .9 else "green")
    p.add(box((.0022, w - .017, h - .017), .0010, 1), T(x + out + .0052, y, z), "cream")
    if out:
        for s in (-1, 1):
            p.add(box((out + .02, .0022, h * .72), .0005, 1), T(x + out / 2 - .012, y + s * (w / 2 - .008), z - h * .05), "steel")
        for k in range(int(out / .009)):  # what is in it: thin glass-hard record cards
            p.add(box((.0022, w - .026, h * g.uniform(.62, .78)), .0004, 1), T(x + out - .008 - k * .008, y + g.uniform(-.002, .002), z) @ R("y", g.uniform(-7, 7)), g.choice(("white", "paper", "alloy")))
    lw = min(w * .52, .060)
    label(p, (x + out + .0062, y, z + h * .15), lw, h * .30, g)
    PULLS.append((x + out + .006, y, z - h * .22))
    # the pull: a cupped brass handle
    pull = lathe([(.0002, .0095), (.0055, .0088), (.0090, .0050), (.0100, 0), (.0088, 0), (.0075, .0044), (.0045, .0074), (.0002, .0080)], 20)
    p.add(pull, T(x + out + .0060, y, z - h * .22) @ AX["x"] @ kit.S(.75, 1.7, 1), "brass")


def cabinet(scale=3):
    """`scale`: what make.py is told to paint it at."""
    M = kit.Model("OrdoCabinet")
    M.palette = dict(NEW)
    M.info_mud, M.lift = 0.02, 0.0
    M.muzzles, M.fx, M.hits, M.layered, M.wear = [], {}, 0, True, 0
    PULLS.clear()
    p = M.part("Body")
    g = random.Random(21)
    X0, X1, WY, TOP = -.95, -.30, .94, 2.16
    # carcass: back, sides with raised panels, plinth, cornice
    p.add(box((.03, WY * 2, TOP - .10), .004, 2), T(X0 + .015, 0, TOP / 2 + .02), "green")
    for s in (-1, 1):
        p.add(box((X1 - X0, .030, TOP - .10), .005, 2), T((X0 + X1) / 2, s * (WY - .015), TOP / 2 + .02), "green")
        for z0, z1 in ((.16, .78), (.84, 1.46), (1.52, 2.02)):
            p.add(box((X1 - X0 - .13, .012, z1 - z0), .005, 3), T((X0 + X1) / 2, s * (WY + .004), (z0 + z1) / 2), "green")
            p.add(box((X1 - X0 - .19, .006, z1 - z0 - .06), .003, 2), T((X0 + X1) / 2, s * (WY + .011), (z0 + z1) / 2), "green")
            for a in (-1, 1):
                for b in (-1, 1):
                    p.bolt(T((X0 + X1) / 2 + a * (X1 - X0 - .152) / 2, s * (WY + .010), (z0 + z1) / 2 + b * (z1 - z0 - .022) / 2) @ AX["y" if s > 0 else "-y"], .0045, .004, "steel")
    p.add(box((X1 - X0 + .03, WY * 2 + .04, .09), .008, 3), T((X0 + X1) / 2 + .01, 0, .045), "frame")
    p.add(box((X1 - X0 + .012, WY * 2 + .016, .022), .004, 2), T((X0 + X1) / 2 + .004, 0, .101), "brass")
    for k, (d, h, z, mat) in enumerate(((.030, .034, TOP - .017, "green"), (.050, .022, TOP + .011, "green"), (.036, .012, TOP + .028, "brass"))):
        p.add(box((X1 - X0 + d, WY * 2 + d, h), .006, 3), T((X0 + X1) / 2 + d * .3, 0, z), mat)
    # uprights and rails that hold the drawers; the middle bay is behind her
    bays = [(-WY + .035, -.375), (.375, WY - .035)]
    for y in (-WY + .022, -.360, .360, WY - .022):
        p.add(box((.030, .030, TOP - .17), .004, 2), T(X1 - .006, y, TOP / 2 + .025), "green")
        p.add(box((.006, .009, TOP - .24), .002, 2), T(X1 + .011, y, TOP / 2 + .025), "brass")
        for z in np.arange(.20, TOP - .1, .26):
            p.bolt(T(X1 + .0100, y + .0105, z) @ AX["x"], .0030, .0026, "steel", washer=False)
    for y0, y1 in bays:
        w = y1 - y0
        # from the floor: deep drawers, a grille, the card drawers, a glazed shelf of spools
        z = .125
        plan = [("deep", .150)] * 2 + [("grille", .16)] + [("cards", .078)] * 14 + [("spools", .325)]
        for kind, h in plan:
            c, zc = (y0 + y1) / 2, z + h / 2
            if kind == "deep":
                for q in range(2):
                    drawer(p, y0 + w * (q + .5) / 2, zc, w / 2, h - .004, g)
            elif kind == "cards":
                for q in range(4):
                    drawer(p, y0 + w * (q + .5) / 4, zc, w / 4, h - .002, g)
            elif kind == "grille":
                p.add(box((.012, w - .006, h - .008), .003, 2), T(X1 + .002, c, zc), "green")
                p.add(box((.004, w - .050, h - .042), .001, 1), T(X1 + .0065, c, zc), "gun")
                for k in range(13):
                    p.add(box((.010, w - .046, .0040), .0012, 1), T(X1 + .011, c, zc - h / 2 + .030 + k * (h - .060) / 12) @ R("y", 32), "steel")
                for a in (-1, 1):
                    for b in (-1, 1):
                        p.bolt(T(X1 + .009, c + a * (w / 2 - .014), zc + b * (h / 2 - .014)) @ AX["x"], .0040, .0035, "steel")
            else:
                spools(p, y0, y1, z, z + h, g)
            z += h
    niche(p, g)
    top_works(p, g)
    chair(p, g)
    cull(M, ("Body",), .60)

    hands = cKDTree(np.array(PULLS))

    def handled(P, N, noise_, step):
        """Grease round every pull, scuffs from shoes low down, dust in the corners of what nobody opened."""
        at = np.stack([-P[:, 1], P[:, 0], P[:, 2]], 1) / scale
        near = hands.query(at, distance_upper_bound=.06)[0]
        rub = np.exp(-(np.minimum(near, .06) / .017) ** 2) * (.35 + .65 * noise_(.03 * scale, 1))
        feet = step(at[:, 2], .46, .14) * step(noise_(.05 * scale, 2), .48, .72) * .6
        old = step(noise_(.22 * scale, 3), .52, .74) * step(noise_(.012 * scale, 4), .35, .7) * .22
        return np.clip(np.maximum(.60 * rub, feet) + old, 0, .75)
    M.soft = [("cream", "handled", handled), ("green", "handled", handled)]
    M.relief = .7
    M.cap = 170000
    return M


def spools(p, y0, y1, z0, z1, g):
    """Reels of ship's log behind an open wire front, some of them run out over the edge."""
    x, w = -.42, y1 - y0
    p.add(box((.008, w, z1 - z0), .001, 1), T(x - .12, (y0 + y1) / 2, (z0 + z1) / 2), "gun")
    for z in (z0 + .006, (z0 + z1) / 2, z1 - .004):
        p.add(box((.23, w, .010), .002, 2), T(x, (y0 + y1) / 2, z), "green")
    for row in range(2):
        z = z0 + .012 + row * (z1 - z0) / 2 + .062
        y = y0 + .035
        while y < y1 - .03:
            if g.random() < .72:
                r = g.uniform(.046, .058)
                th = g.uniform(.014, .022)
                m = T(x + .040 + g.uniform(-.02, .01), y, z - .062 + r) @ R("z", g.uniform(-9, 9)) @ AX["y"]
                full = g.uniform(.45, .92)
                p.add(lathe([(.012, -th / 2), (r, -th / 2), (r, -th / 2 + .0016), (r * full, -th / 2 + .0020), (r * full, th / 2 - .0020), (r, th / 2 - .0016), (r, th / 2), (.012, th / 2), (.012, -th / 2)], 30), m, g.choice(("steel", "alloy", "cream", "brass")))
                p.add(lathe([(r * full - .0002, -th / 2 + .0018), (r * full + .0004, -th / 2 + .0018), (r * full + .0004, th / 2 - .0018)], 30), m, "cable")
                if g.random() < .16:
                    a = m @ Vector((r * full, 0, 0))
                    p.add(tube([(a.x, a.y, a.z), (a.x + .06, a.y + .004, a.z - .02), (-.285, a.y + g.uniform(-.01, .01), z0 + row * (z1 - z0) / 2 + .016), (-.279, a.y + g.uniform(-.02, .02), z0 + row * (z1 - z0) / 2 - .06), (-.276, a.y + g.uniform(-.03, .03), z0 + row * (z1 - z0) / 2 - .13)], .0016, 5, 6), None, "cable")
                y += th + g.uniform(.006, .016)
            else:
                y += g.uniform(.02, .05)
    for k in range(int(w / .032)):
        p.add(tube([(-.292, y0 + .016 + k * .032, z0 + .01), (-.291 + .0012 * math.sin(k * 2.1), y0 + .016 + k * .032, (z0 + z1) / 2), (-.292, y0 + .016 + k * .032, z1 - .01)], .0011, 5, 2), None, "steel")
    for z in (z0 + .02, (z0 + z1) / 2 + .02, z1 - .02):
        p.add(tube([(-.2905, y0 + .01, z), (-.2905, y1 - .01, z)], .0018, 6, 1), None, "steel")


def niche(p, g):
    """The bay behind her: the lamp that shows she is thinking, the plug board her cables come from, the key her man used."""
    x = -.335
    p.add(box((.020, .70, 2.02), .003, 2), T(x - .02, 0, 1.12), "frame")
    # panels of the bay, each with its joints and screws
    for y, z, w, h, mat in ((0, .42, .66, .56, "green"), (0, 1.02, .66, .60, "cream"), (0, 1.66, .66, .62, "cream")):
        p.add(box((.012, w, h), .004, 2), T(x - .004, y, z), mat)
        for a in (-1, 1):
            for k in range(4):
                p.bolt(T(x + .003, y + a * (w / 2 - .014), z - h / 2 + .03 + k * (h - .06) / 3) @ AX["x"], .0042, .0035, "steel")
    # plug board, z .93 to 1.17: rows of sockets, most with nothing in them now
    p.add(box((.026, .34, .25), .006, 3), T(x + .012, 0, 1.045), "polymer")
    p.add(box((.006, .31, .22), .002, 2), T(x + .0265, 0, 1.045), "brass")
    for i in range(6):
        for j in range(9):
            y, z = (j - 4) * .033, 1.045 + (i - 2.5) * .035
            p.add(lathe([(.0050, .002), (.0088, .002), (.0092, .0005), (.0092, -.003)], 16), T(x + .0305, y, z) @ AX["x"], "steel")
            p.add(cyl(.0052, .003, 0, 12), T(x + .0295, y, z) @ AX["x"], "gun")
    # the lamp: a thick glass bullseye in a riveted brass ring, a coil behind it
    c = T(x + .006, 0, 1.62) @ AX["x"]
    p.add(lathe([(.150, -.004), (.156, .004), (.154, .016), (.142, .030), (.126, .034), (.116, .028), (.112, .014), (.112, -.004)], 56), c, "brass")
    p.add(lathe([(.166, -.004), (.170, .002), (.168, .008), (.150, .010)], 56), c, "frame")
    for k in range(14):
        p.bolt(c @ R("z", 360 / 14 * (k + .5)) @ T(.139, 0, .0315), .0058, .0050, "brass")
    p.add(lathe([(.112, .002), (.106, .000), (.090, -.006), (.050, -.012), (.018, -.014), (0, -.014)], 48), c, "chrome")
    for r in (.094, .074, .054):
        p.add(tube([c @ Vector((r * math.cos(a), r * math.sin(a), .004 + .004 * math.sin(a * 3))) for a in np.linspace(0, 2 * math.pi, 25)], .0024, 6, 2), None, "brass")
    p.add(lathe([(.020, -.012), (.022, .004), (.016, .012), (0, .014)], 28), c, "white")
    for k in range(3):
        p.add(tube([c @ R("z", 120 * k) @ Vector((.108, 0, .006)), c @ R("z", 120 * k) @ Vector((.06, .006, .012)), c @ R("z", 120 * k) @ Vector((.018, 0, .010))], .0030, 8, 3), None, "steel")
    # brass tell-tales under it
    for k in range(5):
        y = (k - 2) * .058
        m = T(x + .004, y, 1.41) @ AX["x"]
        p.add(lathe([(.0195, -.002), (.0205, .008), (.0180, .012), (.0165, .008), (.0165, .001), (0, .001)], 28), m, "brass")
        p.add(cyl(.0166, .001, 0, 24), m @ T(0, 0, .002), "paper")
        a = g.uniform(-60, 240)
        p.add(box((.012, .0012, .0008), 0, 1), m @ T(0, 0, .0034) @ R("z", a) @ T(.004, 0, 0), "gun")
        for q in range(9):
            p.add(box((.0028, .0007, .0004), 0, 1), m @ T(0, 0, .0027) @ R("z", -40 + q * 32) @ T(.0135, 0, 0), "gun")
        label(p, (x + .0025, y, 1.371), .040, .010, g)
    # the keyhole: worn bright all round it, a key left in, a tally of scratches beside it
    k = T(x + .004, -.235, 1.30) @ AX["x"]
    p.add(lathe([(.040, -.002), (.042, .004), (.036, .008), (.020, .009), (.018, .012), (.0085, .012), (.0085, .002), (0, .002)], 40), k, "brass")
    for a in range(4):
        p.bolt(k @ R("z", 45 + 90 * a) @ T(.030, 0, .008), .0032, .0025, "steel")
    p.add(cyl(.0060, .052, .001, 14), k @ T(0, 0, .034), "steel")
    p.add(lathe([(.0042, -.0050), (.0205, -.0045), (.0215, 0), (.0205, .0045), (.0042, .0050)], 28), k @ T(0, .0, .076) @ R("x", 90) @ kit.S(1, 1.35, 1), "steel")
    p.add(tube([k @ Vector((0, .024, .078)), k @ Vector((-.012, .036, .066)), k @ Vector((-.050, .030, .030)), k @ Vector((-.075, .012, .012))], .0016, 6, 6, .005), None, "brass")
    label(p, (x + .0025, -.235, 1.235), .070, .020, g)
    for i in range(11):
        for j in range(5):
            p.add(box((.0008, .0011, .016), 0, 1), T(x + .0024, .150 + i * .0155 + j * .0025, 1.315 - (i % 2) * .001) @ R("x", (4 if j < 4 else 62) + g.uniform(-3, 3)), "steel")
    # conduits up both sides of the bay
    for s in (-1, 1):
        for q in range(4):
            y = s * (.262 + q * .020)
            p.add(tube([(x + .012, y, .12), (x + .012, y, .8), (x + .012, y, 1.48 + .05 * q), (x + .012, y - s * .02, 1.60 + .05 * q), (x + .012, y, 1.80), (x + .012, y, 2.10)], .0068 - q * .0009, 9, 5, .010 if q == 1 else 0), None, ("cable", "steel", "lining", "rubber")[q])
        for z in (.30, .62, .86, 1.90, 2.04):
            p.add(box((.020, .092, .014), .003, 2), T(x + .012, s * .292, z), "steel")
            for q in (-1, 1):
                p.bolt(T(x + .0225, s * .292 + q * .038, z) @ AX["x"], .0034, .003, "steel")


def top_works(p, g):
    """On top: two fan housings, and the ducts that take the heat away into the ceiling."""
    z = 2.20
    for s in (-1, 1):
        c = T(-.62, s * .52, z)
        p.add(lathe([(.150, 0), (.156, .006), (.150, .050), (.120, .062), (.112, .056), (.112, .010)], 44), c, "green")
        p.add(cyl(.110, .004, 0, 36), c @ T(0, 0, .010), "gun")
        for k in range(7):
            b = box((.082, .030, .0024), .0008, 1)
            p.add(b, c @ T(0, 0, .030) @ R("z", 360 / 7 * k) @ T(.064, 0, 0) @ R("x", 24), "steel")
        p.add(cyl(.022, .030, .004, 20), c @ T(0, 0, .034), "frame")
        for r in (.045, .070, .095):
            p.add(tube([c @ Vector((r * math.cos(a), r * math.sin(a), .060)) for a in np.linspace(0, 2 * math.pi, 21)], .0018, 6, 2), None, "steel")
        for k in range(4):
            p.add(tube([c @ R("z", 45 + 90 * k) @ Vector((.02, 0, .060)), c @ R("z", 45 + 90 * k) @ Vector((.116, 0, .060))], .0022, 6, 1), None, "steel")
    for k, (y, r) in enumerate(((-.12, .034), (.0, .026), (.10, .040))):
        p.add(tube([(-.58, y, 2.17), (-.58, y, 2.27), (-.66, y * 1.2, 2.36), (-.90, y * 1.4, 2.40)], r, 16, 6, .020 if k != 1 else 0), None, ("alloy", "rubber", "steel")[k])
        p.add(cyl(r * 1.5, .016, .003, 24), T(-.58, y, 2.205), "frame")


def chair(p, g):
    """A steel schoolroom chair somebody bolted down and padded, with arms for hers to lie on."""
    # foot, column, seat
    p.add(lathe([(0, 0), (.215, 0), (.222, .006), (.214, .018), (.120, .034), (.062, .052), (.050, .085), (.048, .40), (.062, .440), (.10, .455), (0, .456)], 48), T(.105, 0, 0), "frame")
    for k in range(8):
        p.bolt(T(.105, 0, .021) @ R("z", 45 * k + 22) @ T(.180, 0, 0), .0095, .009, "steel")
    p.add(lathe([(.053, .20), (.058, .204), (.058, .236), (.053, .240)], 32), T(.105, 0, 0), "brass")
    p.add(box((.43, .43, .026), .008, 3), T(.105, 0, .472), "steel")
    for a, b, r in ((.105, 0, .044),):
        cushion(p, T(a, b, .512), .425, .425, r, (3, 3))
    # back: two bent tubes, a pad, the hole her cables pass over
    for s in (-1, 1):
        p.add(tube([(.02, s * .195, .47), (-.095, s * .205, .49), (-.150, s * .205, .62), (-.165, s * .200, .90), (-.158, s * .175, 1.045), (-.158, s * .10, 1.075), (-.158, 0, 1.078)], .0125, 12, 6), None, "steel")
        for z in (.66, .92):
            p.add(box((.030, .050, .030), .004, 2), T(-.150, s * .190, z), "frame")
            p.bolt(T(-.135, s * .200, z) @ AX["x"], .0055, .005, "steel")
    cushion(p, T(-.118, 0, .80) @ R("y", 86), .36, .37, .040, (3, 3))
    # arms
    for s in (-1, 1):
        y = s * .226
        p.add(tube([(.02, s * .205, .475), (.05, y + s * .022, .56), (.06, y + s * .024, .68), (.075, y + s * .010, .774)], .0125, 12, 5), None, "steel")
        p.add(tube([(.25, s * .205, .475), (.27, y + s * .022, .56), (.27, y + s * .024, .68), (.262, y + s * .010, .774)], .0125, 12, 5), None, "steel")
        p.add(box((.300, .066, .012), .005, 2), T(.175, y, .782), "steel")
        cushion(p, T(.175, y, .800), .300, .072, .018, (1, 0))
        for x in (.05, .30):
            p.bolt(T(x, y, .7745) @ AX["-z"], .0055, .005, "steel")
    # a foot plate on two arms
    for s in (-1, 1):
        p.add(tube([(.18, s * .10, .455), (.30, s * .11, .36), (.40, s * .115, .16), (.45, s * .115, .082)], .0115, 12, 5), None, "steel")
    p.add(box((.33, .36, .014), .004, 2), T(.555, 0, .084), "frame")
    for i in range(9):  # tread bars
        for j in range(4):
            p.add(box((.046, .0060, .0042), .0018, 2), T(.425 + i * .0325, (j - 1.5) * .088 + (.022 if i % 2 else -.022), .0925) @ R("z", 45 if i % 2 else -45), "steel")
    for a in (-1, 1):
        for b in (-1, 1):
            p.bolt(T(.555 + a * .145, b * .160, .092), .0065, .005, "steel")


def cushion(p, m, sx, sy, h, tufts):
    """Old leather over stuffing: piped edge, pulled in at its buttons, creased between them."""
    n = 44
    k = max(8, int(n * sy / sx)) if sy < sx else n
    n = n if sy <= sx else n
    bm = bmesh.new()
    knobs = [((i + 1) / (tufts[0] + 1) * 2 - 1, (j + 1) / (tufts[1] + 1) * 2 - 1) for i in range(tufts[0]) for j in range(tufts[1])]
    vs = {}
    for i in range(n + 1):
        for j in range(k + 1):
            u, v = i / n * 2 - 1, j / k * 2 - 1
            z = h * (1 - .55 * abs(u) ** 5) * (1 - .55 * abs(v) ** 5)
            for a, b in knobs:
                d = math.hypot((u - a) * sx, (v - b) * sy) / 2
                z -= h * .42 * math.exp(-(d / .018) ** 2) + h * .14 * math.exp(-(d / .045) ** 2)
            z += .0030 * noise.noise(Vector((u * 5, v * 5, h * 90))) + .0014 * noise.noise(Vector((u * 16, v * 14, h * 50)))
            e = 1 - .012 * (1 - abs(u)) * 0
            vs[i, j] = bm.verts.new((u * sx / 2 * e, v * sy / 2 * e, z))
    for i in range(n):
        for j in range(k):
            bm.faces.new((vs[i, j], vs[i + 1, j], vs[i + 1, j + 1], vs[i, j + 1]))
    rim = [vs[i, 0] for i in range(n + 1)] + [vs[n, j] for j in range(1, k + 1)] + [vs[i, k] for i in range(n - 1, -1, -1)] + [vs[0, j] for j in range(k - 1, 0, -1)]
    low = [bm.verts.new((v.co.x * .99, v.co.y * .99, -h * .30)) for v in rim]
    for a in range(len(rim)):
        b = (a + 1) % len(rim)
        bm.faces.new((rim[b], rim[a], low[a], low[b]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, m, "leather")
    pipe = [m @ Vector((v.co.x * 1.0, v.co.y * 1.0, v.co.z)) for v in rim][::3] if rim[0].is_valid else []
    if pipe:
        p.add(tube(pipe + [pipe[0]], .0030, 7, 2), None, "leather")
    for a, b in knobs:
        p.add(lathe([(0, .0040), (.005, .0032), (.0085, .0006), (.0080, -.001)], 16), m @ T(a * sx / 2, b * sy / 2, h * .46), "brass" if tufts == (1, 0) else "leather")
