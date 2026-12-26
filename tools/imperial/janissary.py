"""The Concord janissary's armour, made on a creator body (docs/design/imperial.md). x forward, y left, z up, metres.

An old empire's household guard carried into space: fluted helmet with a plume and a mail veil, a round crown disc on the chest, plates over
mail, a sash, baggy trousers in greaves, a blue cape. Off-white plate and worn gold as on the Concord's ship. build(body, rank) -> kit Model;
every part names the bone it rides on (info["bone"]), or "skin" / "cloth" for parts that bend.
"""
import os
from fit import *

BODY = os.environ.get("IMP_BODY", "/home/user/work/Male.npz")
RANK = os.environ.get("IMP_RANK", "line")
CLOTH = os.environ.get("IMP_CLOTH", "")  # folder with the draped cloth from drape.py

GOLD = (178, 134, 62)
PAL = {
    "armour": dict(scan="PaintedMetal004", tile=0.5, tint=(204, 199, 186), detail=0.7, rough=0.42, rvar=0.7, paint=1, bump=0.00010),
    "frame": dict(scan="PaintedMetal004", tile=0.42, tint=(92, 93, 95), detail=0.7, rough=0.46, rvar=0.7, paint=1, bump=0.00010),
    "brass": dict(scan="Metal048A", tile=0.22, tint=GOLD, detail=0.9, rough=0.30, rvar=0.8, metal=1, bump=0.00003),
    "steel": dict(scan="Metal032", tile=0.3, tint=(142, 140, 138), detail=0.9, rough=0.36, metal=1, bump=0.00005),
    "chrome": dict(scan="Metal049A", tile=0.3, tint=(58, 62, 72), detail=0.8, rough=0.30, metal=1, bump=0.00003),
    "fabric": dict(scan="Fabric045", tile=0.10, tint=(24, 46, 104), detail=0.9, rough=0.88, bump=0.0004),
    "shell": dict(scan="Fabric061", tile=0.10, tint=(150, 114, 60), detail=1.0, rough=0.55, rvar=0.5, metal=0.35, bump=0.0005),
    "carbon": dict(scan="Fabric062", tile=0.16, tint=(47, 50, 60), detail=0.9, rough=0.90, bump=0.0006),
    "polymer": dict(scan="Leather026", tile=0.20, tint=(62, 40, 27), detail=0.8, rough=0.55, bump=0.0004),
    "mesh": dict(scan="Chainmail004", tile=0.11, tint=(120, 118, 114), detail=1.0, rough=0.40, metal=1, bump=0.0016),
    "rubber": dict(scan="Rubber004", tile=0.2, tint=(26, 26, 28), detail=0.7, rough=0.8, bump=0.0002),
    "glass": dict(scan="Metal032", tile=1.0, tint=(12, 30, 96), detail=0.1, rough=0.10, rvar=0.05, bump=0.0),
    "glow": dict(scan="Metal032", tile=1.0, tint=(110, 170, 230), detail=0.1, rough=0.2, rvar=0.1, bump=0.0, emit=(70, 140, 235)),
    "soot": dict(scan="Fabric062", tile=0.05, tint=(30, 62, 140), detail=0.6, rough=0.85, bump=0.0001),
    "patina": (150, 112, 74),
    "soil": (84, 74, 62),
}


def ellipse(a, rx, ry, p=2.0):
    """Reach of a superellipse at a (radians)."""
    c, s = abs(math.cos(a)), abs(math.sin(a))
    return ((c / rx) ** p + (s / ry) ** p) ** (-1 / p)


def boss(r, h, mat="brass", ring="brass"):
    """A round stud: dome in a ring."""
    return [(lathe([(r, 0), (r, h * .35), (r * .86, h * .5), (r * .80, h * .2), (r * .66, h * .3), (r * .45, h * .85), (r * .2, h), (0, h * 1.02)], 28), Matrix(), mat)]


def rope(r, w, n):
    """A twisted rim: beads leaning round a circle."""
    out = []
    for i in range(n):
        a = 360 * i / n
        out.append((moved(ball(w, 6, 1.0), S(1.0, 1.9, .9)), R("z", a) @ T(r, 0, 0) @ R("z", 38), "brass"))
    return out


def disc(size, enamel=True):
    """The crown disc of the breastplate, facing +z."""
    r = size
    out = [(lathe([(r * .97, -.030), (r, -.006), (r, .004), (r * .955, .0065), (r * .92, .004), (r * .915, .003)], 64), Matrix(), "brass"),
           (lathe([(r * .915, .003), (r * .74, .0052)], 64), Matrix(), "glass" if enamel else "brass"),
           (lathe([(r * .74, .0052), (r * .725, .008), (r * .69, .008), (r * .675, .0055)], 64), Matrix(), "brass"),
           (lathe([(r * .675, .0055), (r * .5, .0085), (r * .25, .0105), (0, .011)], 64), Matrix(), "armour")]
    out += rope(r * .957, .0030, 56)
    for i in range(7):  # the seven shores: a star in the enamel for each
        a = math.radians(90 + 360 * i / 7)
        pts = [((.0085 if j % 2 == 0 else .0034) * math.cos(math.pi * j / 5 + math.pi / 2), (.0085 if j % 2 == 0 else .0034) * math.sin(math.pi * j / 5 + math.pi / 2)) for j in range(10)]
        out.append((moved(prism(pts, .003, .0004, 1), R("x", -90)), T(r * .828 * math.cos(a), r * .828 * math.sin(a), .0045) @ R("z", math.degrees(a) - 90), "brass"))
    # sun rays behind the crown
    for i in range(24):
        a = 360 * i / 24
        out.append((taper([(r * .30, 0, .0108), (r * (.62 if i % 2 else .52), 0, .0072)], .0024, .0006, 5, .5), R("z", a), "brass"))
    out += [(bm, T(0, -r * .20, .0105) @ m, mt) for bm, m, mt in crown(r * .80, .006)]
    return out


def feather(L, w, seed, curl=.35):
    """One plume feather rising along +z, bending to -x: a quill and rows of barbs."""
    rg = np.random.default_rng(seed)
    f = lambda t: np.array([-curl * L * t ** 2.4, 0, L * (t - .10 * t ** 3)])
    out = [(taper([f(t) for t in np.linspace(0, 1, 12)], .0016, .0004, 5), Matrix(), "brass")]
    bm = bmesh.new()
    for i in range(46):
        t = .10 + .90 * i / 45
        p = f(t)
        d = f(min(1, t + .01)) - f(t - .01)
        d /= np.linalg.norm(d)
        L1 = w * math.sin(math.pi * (t * .86 + .10)) ** .7 * rg.uniform(.85, 1.1)
        for s in (-1, 1):
            out_ = np.array([0, s, 0]) * .85 + d * rg.uniform(.5, .75) + np.array([rg.uniform(-.25, .1), 0, 0])
            out_ /= np.linalg.norm(out_)
            q = [p, p + out_ * L1 * .5 + np.array([-.0015, 0, 0]), p + out_ * L1 + np.array([-.006, 0, -.004])]
            wd = d * .0034
            a = [bm.verts.new(q[0] - wd * .6), bm.verts.new(q[0] + wd * .6), bm.verts.new(q[1] + wd), bm.verts.new(q[1] - wd), bm.verts.new(q[2])]
            bm.faces.new((a[0], a[1], a[2], a[3]))
            bm.faces.new((a[3], a[2], a[4]))
    bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=.0006)
    out.append((bm, Matrix(), "soot"))
    return out


def build(path=None, rank=None):
    B = Body(path or BODY)
    rank = rank or RANK
    k = B.height / 1.7473
    M = Model("Janissary_" + rank.capitalize())
    M.body = B
    M.palette = PAL
    b = lambda n: B.bone(n)
    Sh, El, Wr, Hi, Kn, An = (b(n) for n in ("upperarm_l", "lowerarm_l", "hand_l", "thigh_l", "calf_l", "foot_l"))
    waist, ribs, neck, head = b("spine_01")[2], b("spine_03")[2], b("neck_01")[2], b("head")
    st = (neck - waist) / (1.503 - 1.027)  # torso scale
    z = lambda q: waist + (q - 1.027) * st  # torso heights as on the man's body
    cx = .03 * k

    # ---- fields ----
    To = Field(B, ["pelvis", "spine*", "clavicle*", "breast*", "belly"], (cx, 0, 0), (0, 0, 1), (1, 0, 0), z(.84), z(1.47), smooth=(1.4, 1.5))
    Lg = Field(B, ["calf_l"], Kn, An - Kn, (1, 0, 0), 0, np.linalg.norm(An - Kn), smooth=(1.5, 2))
    Th = Field(B, ["thigh_l", "thigh_soft_l", "calf_l"], Hi, Kn - Hi, (1, 0, 0), .10 * k, np.linalg.norm(Kn - Hi) + .12 * k, smooth=(2, 3))
    Fa = Field(B, ["lowerarm*l"], El, Wr - El, (1, 0, 0), 0, np.linalg.norm(Wr - El), smooth=(1.5, 2))
    Ft = Field(B, ["foot_l", "ball_l"], (An[0] + .03 * k, An[1] + .003, 0), (0, 0, 1), (1, 0, 0), .002, .095 * k, nh=40, smooth=(1.0, 1.2))
    Hd = Field(B, ["head", "neck_01"], (.062 * k + head[0] - .047 * k, 0, head[2]), (0, 0, 1), (1, 0, 0), -.10 * k, .13 * k, smooth=(1.2, 2.0))
    lf = lambda h: head[2] + h  # head heights from the head bone

    # ================= torso =================
    c = M.part("Chest", (cx, 0, z(1.25)), bone="spine_03")
    keel = lambda a, w=14: math.exp(-(a / w) ** 2)
    side = lambda a: (abs(a) / 78) ** 4
    front = patch(c, To, lambda v: -lerp(80, 47, v ** 2.2), lambda v: lerp(80, 47, v ** 2.2),
                  lambda u: z(1.165) + .045 * k * abs(2 * u - 1) ** 1.6, lambda u: z(1.425) + .012 * abs(2 * u - 1) ** 2,
                  lambda a, h, u, v: .020 * k + .012 * keel(a, 20) * (1 - .5 * v) + .010 * math.sin(math.pi * v) - .004 * side(a), 34, 20, .004, edge=.010, lift=.0014, bead=.0030)
    # panel lines: a raised second plate low on each side, louvres on it, rivets round the edge
    for s in (-1, 1):
        f0 = lambda u, v, s=s: front.at(.5 + s * lerp(.27, .455, u), lerp(.10, .52, v) + .05 * u, .0035)
        g = (lambda u, v: f0(1 - u, v)) if s < 0 else f0
        q = sheet(c, g, 8, 6, .003, "frame", edge=.0035, edgemat="frame", lift=.0006, bead=0)
        for i in range(5):
            m = q.frame(.5, .20 + .15 * i, .0015)
            c.add(box((.046, .007, .005), .0016, 2), m @ R("x", 24), "armour")
        c.bolts([], 0)
        for u, v in ((.08, .08), (.92, .08), (.08, .92), (.92, .92)):
            c.add(ball(.0026, 8, .6), q.frame(u, v, .0008), "steel")
    for i in range(23):
        u = .03 + .94 * i / 22
        for v in (.045, .955):
            if abs(u - .5) > .03 or v < .5:
                c.add(ball(.0022, 8, .6), front.frame(u, v, .0012), "steel")
    dm = front.frame(.5, .58, 0)
    nn = (Vector(dm.to_3x3() @ Vector((0, 0, 1))) + Vector((1.6, 0, 0))).normalized()  # stands nearly upright, sunk into the plate
    dm = T(*(dm.translation + Vector((.004, 0, 0)))) @ Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))) @ R("x", -math.degrees(math.asin(nn.z)))
    put(c, disc(.082 * k), dm)
    for sg in (-1, 1):  # corner scrolls at the neck, a running vine below the disc
        fl = front.flat(.5 + sg * .30, .90)
        lay(c, front, flourish(.060 * k, .0019), lambda x, y, fl=fl, sg=sg: fl(-sg * x + sg * .034, -y))
    fl = front.flat(.5, .105)
    lay(c, front, rinceau(.20 * k, .016 * k, 6, .0017), fl)
    back = patch(c, To, lambda v: lerp(100, 128, v ** 2.2), lambda v: lerp(260, 232, v ** 2.2), z(1.15), z(1.43),
                 lambda a, h, u, v: .018 * k + .006 * math.sin(math.pi * v) + .006 * math.exp(-((a - 180) / 10) ** 2), 30, 18, .004, edge=.010, lift=.0014, bead=.0030)
    for s in (-1, 1):  # shoulder and side straps with buckles
        for zz in (1.20, 1.28):
            pts = [To.at(s * a, z(zz) + .02 * math.sin(math.radians(a * 2)), .013) for a in np.linspace(66, 114, 9)]
            c.add(taper(pts, .013, .013, 8, .22, [To.at(s * a, z(zz), 1) - To.at(s * a, z(zz)) for a in np.linspace(66, 114, 9)]), None, "polymer")
            m = Surf(lambda u, v, s=s, zz=zz: To.at(s * (90 + (u - .5) * 10), z(zz) + (v - .5) * .04 * s, .0185)).frame(.5, .5)
            c.add(cut(box((.024, .034, .005), .0015, 1), [box((.014, .022, .02), .001, 1)]), m, "brass")
            c.add(box((.003, .024, .004), .001, 1), m, "brass")
    # abdomen: lames that slide over each other
    ab = M.part("Belly", (cx, 0, z(1.10)), bone="spine_01")
    for i in range(5):
        z1 = 1.185 - .030 * i
        s = patch(ab, To, -92, 92, z(z1 - .040), z(z1), lambda a, h, u, v, i=i: .010 * k + .0025 * (4 - i) * .4 + .006 * (1 - v) + .004 * keel(a, 16), 26, 4, .003, "frame" if i % 2 else "armour",
                  edge=.004, lift=.0008, bead=.0018, sides=(0, 0, 1, 0))
        for j in range(9):
            ab.add(ball(.0022, 8, .6), s.frame(.05 + .9 * j / 8, .45, .0004), "brass")

    # collar and gorget
    g = M.part("Gorget", (cx, 0, z(1.46)), bone="spine_03")
    n0 = np.array([.040 * k, 0])
    def mantle(u, v, top=1.505, low=1.428, r0=.083, dx=.165, dy=.206, o=0.0):
        a = 2 * math.pi * u
        t = v
        rx, ry = lerp(dx, r0 + .006, t ** .7) * k, lerp(dy, r0, t ** .62) * k
        r_ = ellipse(a, rx + o, ry + o)
        x0 = lerp(cx + .002, n0[0] - .004, t)
        zz = lerp(low, top, t ** 1.25) - .030 * math.cos(a) * (1 - t) - .004 * abs(math.sin(a)) ** 2 * (1 - t)
        return (x0 + r_ * math.cos(a), r_ * math.sin(a), z(zz))
    mt = sheet(g, mantle, 56, 10, .0035, closed=True, edge=.009, lift=.0013, bead=.0028)
    for i in range(2):
        def ring(u, v, i=i):
            a = 2 * math.pi * u
            r_ = ellipse(a, (.084 - .003 * i) * k, (.079 - .004 * i) * k) + .010 * (1 - v)
            return (n0[0] - .004 * i + r_ * math.cos(a), r_ * math.sin(a), z(1.494 + .022 * i + .026 * v) - .010 * math.cos(a) + .004 * i)
        sheet(g, ring, 48, 4, .003, "frame" if i == 0 else "armour", closed=True, edge=.0035, lift=.0008, bead=.0022, sides=(0, 0, 0, 1))
    for sg in (-1, 1):
        def tv(x, y, sg=sg):
            return ((sg * (.145 * 1) + x / .95 / k) % 1.0, .50 + y / .10)
        lay(g, mt, rinceau(.20 * k, .013, 7, .0016), tv)
    # cape brooches: a sun disc on each collarbone, a chain between them over the breast
    pins = []
    for sg in (1, -1):
        m = mt.frame((sg * .125) % 1.0, .12, .006)
        pins.append(np.array(m.translation))
        g.add(lathe([(.030, -.004), (.030, .003), (.027, .006), (.024, .003), (.018, .004), (.010, .010), (0, .011)], 36), m, "brass")
        g.add(ball(.0105, 14, .7), m @ T(0, 0, .009), "glass")
        put(g, rope(.0285, .0020, 30), m @ T(0, 0, .004))
    ch = M.part("Chain", (cx, 0, z(1.40)), bone="spine_03")
    for d in (.030, .052):
        P = []
        for t in np.linspace(.05, .95, 41 if d < .04 else 47):
            p = lerp(pins[0], pins[1], t)
            a = math.degrees(math.atan2(p[1], .13))
            zz = p[2] - d * k * 4 * t * (1 - t) - .012
            P.append(To.at(math.degrees(math.atan2(p[1], To.r(0, zz) * .8)), min(zz, z(1.425)), .0385 + .010 * (4 * t * (1 - t))))
        for i, (p, q) in enumerate(zip(P, P[1:])):
            dr = Vector(q - p)
            m = T(*((p + q) / 2)) @ dr.to_track_quat("X", "Z").to_matrix().to_4x4() @ R("x", 90 * (i % 2) + 20)
            L = dr.length * .78
            ch.add(taper([(L * math.cos(w), .0030 * math.sin(w), 0) for w in np.linspace(0, 2 * math.pi, 11)], .0009, .0009, 5), m, "brass")

    # ================= waist =================
    w = M.part("Sash", (cx, 0, z(1.02)), bone="spine_01")
    rg = np.random.default_rng(3)
    ph = rg.uniform(0, 6.28, 8)
    def sash(u, v):
        a = 360 * u
        t = math.radians(a)
        fold = .0045 * math.sin(v * 34 + 1.2 * math.sin(2 * t + ph[0]) + ph[1]) + .003 * math.sin(v * 21 - 2.0 * math.sin(3 * t + ph[2]))
        return To.at(a, z(.972) + v * .088 * st + .006 * math.sin(t * 2 + ph[3]) - .010 * math.cos(t), .018 * k + .010 * math.sin(math.pi * v) + fold)
    sheet(w, sash, 72, 26, .006, "fabric", closed=True, edge=0, edgemat="fabric", bead=0, back="fabric")
    belt = M.part("Belt", (cx, 0, z(1.0)), bone="pelvis")
    bz = lambda a: z(.990) - .012 * math.cos(math.radians(a)) + .006 * math.sin(math.radians(a))
    bs = Surf(lambda u, v: To.at(360 * u, bz(360 * u) + (v - .5) * .040, .034 * k))
    sheet(belt, bs.fn, 72, 2, .004, "polymer", closed=True, edge=.003, edgemat="brass", lift=.0006, bead=0, back="polymer")
    m = bs.frame(0.0, .5, .004)
    belt.add(box((.086, .066, .008), .006, 3), m, "brass")
    belt.add(box((.074, .054, .004), .004, 2), m @ T(0, 0, .0045), "glass")
    put(belt, crown(.044, .004), m @ T(0, -.016, .006))
    put(belt, rope(.0, .0, 0), m)
    for i in range(30):  # studs and hanging plaques along the belt
        a = 12 / 360 + (1 - 24 / 360) * i / 29
        if i % 3 == 0:
            belt.add(box((.020, .024, .004), .002, 2), bs.frame(a, .5, .003), "brass")
            belt.add(ball(.0045, 10, .6), bs.frame(a, .5, .005), "glass")
        else:
            belt.add(ball(.0036, 8, .7), bs.frame(a, .5, .001), "brass")
    # pouches and a comm unit on the right, power cells behind
    for a, sz, mat in ((-62, (.062, .078, .034), "polymer"), (-88, (.052, .070, .032), "polymer"), (118, (.058, .074, .034), "polymer"), (145, (.050, .060, .034), "frame"), (-145, (.050, .060, .034), "frame")):
        m = bs.frame((a / 360) % 1, .2, .018)
        belt.add(box(sz, .009, 3), m @ T(0, -.010, 0), mat)
        belt.add(box((sz[0] * 1.06, sz[1] * .46, sz[2] * 1.12), .007, 3), m @ T(0, sz[1] * .20, .001), mat)
        belt.add(box((.014, .024, .005), .002, 1), m @ T(0, -.004, sz[2] * .56), "brass")
        if mat == "frame":
            belt.add(box((.024, .006, .004), .0015, 1), m @ T(0, .016, sz[2] * .56), "glow")
    # sash knot and tails at the left front
    kn = bs.frame(.135, .75, .016)
    belt.add(moved(ball(.026, 16, .8), S(1.15, .95, 1)), kn, "fabric")
    for j, (dx, L, rz) in enumerate(((-.012, .30, -4), (.020, .25, 7))):
        o = np.array(kn.translation)
        n_ = np.array(kn.to_3x3() @ Vector((0, 0, 1)))
        x_ = np.array(kn.to_3x3() @ Vector((1, 0, 0)))
        def tail(u, v, dx=dx, L=L, rz=rz, j=j):
            wd = lerp(.018, .040, min(1, v * 2.4)) * (1 if v < .98 else 1)
            f = .006 * math.sin(u * 9 + v * 4 + j) * min(1, v * 3)
            x = dx + (u - .5) * 2 * wd + math.tan(math.radians(rz)) * L * v
            return o + x_ * x + n_ * (.016 + f + .055 * v + .004 * j) + np.array([0, 0, -L * v * k])
        s = sheet(belt, lambda u, v, t_=tail: t_(1 - u, v), 8, 22, .0025, "fabric", edge=.004, edgemat="shell", lift=.0004, bead=0, back="fabric")
        sheet(belt, lambda u, v, s=s: s.at(u, .86 + .10 * v, .0012), 8, 3, .001, "shell", edge=0, edgemat="shell", bead=0)
        for i in range(13):
            p = s.at(.04 + .92 * i / 12, .995)
            belt.add(taper([p, p + np.array([0, .001 * math.sin(i), -.018]), p + np.array([.001 * math.cos(i * 2), .002 * math.sin(i * 3), -.040])], .0022, .0014, 5), None, "shell")

    # ================= skirts of the coat =================
    if not (CLOTH and os.path.exists(f"{CLOTH}/skirt.npz")):
        pass
    sk = M.part("Skirt", (cx, 0, z(.95)), cloth="skirt")
    drape(sk, "skirt", lambda u, v: skirt_rest(To, z, k, cx, u, v), 96, 40, .0026, .030, k)

    tb = M.part("Tabard", (cx + .1, 0, z(.95)), bone="pelvis", cloth="tabard")
    def tab(u, v):
        x = (u - .5) * lerp(.135, .175, v) * k
        h = z(.985) - v * .43 * k + .030 * k * abs(2 * u - 1) * -1 * (v > .97) * 0 - .035 * k * (1 - abs(2 * u - 1)) * v
        a = math.degrees(math.atan2(x, .13 * k))
        return np.array([To.at(a, max(h, z(.90)), .026 * k)[0] + .012 * math.sin(math.pi * v) * k + .006 * math.sin(u * 11 + 1) * v, x, h])
    ts = sheet(tb, lambda u, v: tab(u, 1 - v), 14, 26, .0028, "fabric", edge=.016, edgemat="shell", lift=.0006, bead=.0020, beadmat="shell", back="fabric")
    put(tb, crown(.085 * k, .003), ts.frame(.5, .28, .001))
    lay(tb, ts, rinceau(.24 * k, .030, 3, .0024), ts.flat(.5, .70, 90), "brass", .001, .5, 4)

    # tassets: scales over the front of each thigh
    ta = M.part("TassetL", (cx, .10, z(.95)), bone="pelvis", bone2="thigh_l", share=.45)
    for i in range(5):
        h1 = .962 - .046 * i
        sp = 1 + .05 * i
        def tas(u, v, i=i, h1=h1, sp=sp):
            a = lerp(19 + 1.2 * i, 80 - 3.0 * i, u)
            h = z(h1) - (1 - v) * .062 * k - .016 * math.sin(math.pi * u) * (1 - v) * 1.0
            base = To.at(a, max(h, z(.90)), .030 * k + .0015 * (5 - i) + .010 * (1 - v) + .010 * i + .012 * math.sin(math.pi * u))
            base[2] = h
            return base
        s = sheet(ta, tas, 16, 6, .003, "armour" if i % 2 == 0 else "frame", back="frame", edge=.005, lift=.0009, bead=.0021, sides=(1, 1, 1, 0))
        for j in range(5):
            ta.add(ball(.0026, 8, .6), s.frame(.12 + .19 * j, .62, .0003), "brass")
        if i in (0, 2, 4):
            lay(ta, s, rinceau(.105 * k, .013, 4, .0014), s.flat(.5, .34))
    M.like("TassetR", "TassetL", MIRROR, (cx, -.10, z(.95)), bone="pelvis", bone2="thigh_r", share=.45)

    # ================= arms =================
    ax = (El - Sh) / np.linalg.norm(El - Sh)
    fwd = np.array([1.0, 0, 0])
    out = -np.cross(ax, fwd)  # away from the body, up
    def shoulder(a, h, r):
        """a: 0 on top/outside, +90 to the front."""
        t = math.radians(a)
        return Sh + ax * h + (out * math.cos(t) + fwd * math.sin(t)) * r
    pa = M.part("PauldronL", tuple(Sh), bone="upperarm_l", bone2="clavicle_l", share=.35)
    def cap(u, v):
        a = lerp(-104, 104, u)
        h = lerp(-.092, .058, v) - .012 * math.cos(math.radians(a)) * (1 - v)
        t = min(1.0, (h + .112) / .15)
        r_ = (.030 + .078 * math.sin(math.pi / 2 * t) ** .8) * (1 + .05 * math.cos(math.radians(a)))
        return shoulder(a, h * k, r_ * k + .004 * math.exp(-(a / 9) ** 2))
    cp = sheet(pa, cap, 32, 16, .004, back="frame", edge=.009, lift=.0014, bead=.0030)
    um = cp.frame(.5, .60, .003)
    put(pa, [(lathe([(.034, -.003), (.034, .003), (.031, .006), (.028, .0035), (0, .0075)], 40), Matrix(), "brass")] + rope(.0325, .0020, 34), um)
    put(pa, [(b_, T(0, -.010, .006) @ m_, q_) for b_, m_, q_ in crown(.036, .003)], um)
    for sg in (-1, 1):
        fl = cp.flat(.5 + sg * .27, .55)
        lay(pa, cp, rinceau(.080 * k, .022, 2, .0020), lambda x, y, fl=fl: fl(x, y))
    for i in range(15):
        pa.add(ball(.0023, 8, .6), cp.frame(.05 + .9 * i / 14, .945, .0012), "steel")
    p2 = M.part("LamesL", tuple(Sh), bone="upperarm_l")
    for i in range(3):
        def lame(u, v, i=i):
            a = lerp(-98 + 5 * i, 98 - 5 * i, u)
            h = .036 + .034 * i + .050 * v + .010 * math.cos(math.radians(a))
            return shoulder(a, h * k, (.099 - .004 * i + .006 * v) * k)
        s = sheet(p2, lame, 26, 5, .003, "frame" if i % 2 == 0 else "armour", edge=.005, lift=.0009, bead=.0023, sides=(1, 1, 0, 1))
        for j in range(7):
            p2.add(ball(.0025, 8, .6), s.frame(.10 + .8 * j / 6, .55, .0003), "brass")
    for i in range(9):  # a leather fringe under the last lame, gold tips
        a = lerp(-72, 72, i / 8)
        P = [shoulder(a, h * k, r_ * k) for h, r_ in ((.135, .090), (.165, .092), (.190, .088))]
        p2.add(taper(P, .0095, .0085, 8, .20, [shoulder(a, 0, 1) - shoulder(a, 0, 0)] * 3), None, "polymer")
        p2.add(ball(.0048, 8, .8), T(*lerp(P[1], P[2], .7)), "brass")
    M.like("PauldronR", "PauldronL", MIRROR, (Sh[0], -Sh[1], Sh[2]), bone="upperarm_r", bone2="clavicle_r", share=.35)
    M.like("LamesR", "LamesL", MIRROR, (Sh[0], -Sh[1], Sh[2]), bone="upperarm_r")

    fa = M.part("BracerL", tuple(El), bone="lowerarm_l")
    L = np.linalg.norm(Wr - El)
    o = 270  # the outside of the arm in this field
    vb = patch(fa, Fa, lambda v: o - lerp(88, 100, v), lambda v: o + lerp(88, 100, v), lambda u: .035 * k - .060 * k * math.sin(math.pi * u) ** 2.2, lambda u: L * .93 - .008 * math.sin(math.pi * u),
               lambda a, h, u, v: .011 * k + .010 * (1 - v) ** 2 + .004 * v ** 4 + .003 * math.exp(-((a - o) / 8) ** 2), 26, 18, .0035, edge=.007, lift=.0012, bead=.0026)
    fl = vb.flat(.5, .52, 90)
    lay(fa, vb, rinceau(.150 * k, .024, 4, .0021), fl)
    for sg in (-1, 1):
        fl = vb.flat(.5 + sg * .30, .5, 90)
        lay(fa, vb, rinceau(.150 * k, .009, 8, .0012), fl)
    iv = patch(fa, Fa, o + 104, o + 256, .05 * k, L * .86, lambda a, h, u, v: .009 * k, 18, 10, .003, "frame", edge=.004, lift=.0008, bead=.0018)
    for h in (.30, .72):
        for sg in (-1, 1):
            m = Surf(lambda u, v, h=h, sg=sg: Fa.at(o + sg * (100 + (u - .5) * 14 * sg), L * h + (v - .5) * .02 * -1, .016 * k)).frame(.5, .5)
            fa.add(box((.030, .014, .005), .002, 1), m, "polymer")
            fa.add(box((.012, .018, .005), .002, 1), m @ T(0, 0, .002), "brass")
    # elbow cup with a round boss
    em = T(*(El - out * 0)) @ Vector(tuple(-np.array([1, 0, 0]) * .75 + out * .66)).to_track_quat("Z", "Y").to_matrix().to_4x4()
    el = M.part("ElbowL", tuple(El), bone="lowerarm_l", bone2="upperarm_l", share=.5)
    el.add(lathe([(.050 * k, .030), (.052 * k, .034), (.049 * k, .046), (.040 * k, .058), (.025 * k, .067), (0, .071)], 40), em, "armour")
    el.add(lathe([(.0525 * k, .028), (.0555 * k, .031), (.0525 * k, .036), (.050 * k, .033)], 40), em, "brass")
    put(el, boss(.019, .009), em @ T(0, 0, .066))
    M.like("BracerR", "BracerL", MIRROR, (El[0], -El[1], El[2]), bone="lowerarm_r")
    M.like("ElbowR", "ElbowL", MIRROR, (El[0], -El[1], El[2]), bone="lowerarm_r", bone2="upperarm_r", share=.5)
    # back of the hand
    ha = M.part("HandL", tuple(Wr), bone="hand_l")
    Mi = b("middle_01_l") if "middle_01_l" in B.bones else Wr + (Wr - El) * .4
    d = (Mi - Wr) / np.linalg.norm(Mi - Wr)
    Ix, Pi = b("index_01_l"), b("pinky_01_l")
    across = (Ix - Pi) / np.linalg.norm(Ix - Pi)
    nb = np.cross(d, across)
    nb = nb / np.linalg.norm(nb)
    nb = nb if nb.dot(out) > 0 else -nb
    LH = np.linalg.norm(Mi - Wr)
    tree = BVHTree.FromPolygons([Vector(p) for p in B.v], [tuple(map(int, t)) for t in B.faces(["hand_l", "lowerarm*l", "index*l", "middle*l", "ring*l", "pinky*l", "thumb*l"])])
    def hand(u, v, h0, h1, wd):
        p = Wr + d * lerp(h0, h1, v) * LH + across * (u - .5) * wd * k
        hit = tree.ray_cast(Vector(p + nb * .12), Vector(-nb), .2)
        q = .12 - hit[3] if hit[0] is not None else 0
        return p, q
    def handplate(h0, h1, wd, off, mat, nv=6):
        G = np.array([[hand(u, v, h0, h1, wd)[1] for u in np.linspace(0, 1, 13)] for v in np.linspace(0, 1, 9)])
        G = nd.gaussian_filter(np.maximum(G, np.median(G) - .008), 1.6, mode="nearest")
        def fn(u, v):
            q = nd.map_coordinates(G, [[min(max(v, 0), 1) * 8], [min(max(u, 0), 1) * 12]], order=1, mode="nearest")[0]
            return Wr + d * lerp(h0, h1, v) * LH + across * (u - .5) * wd * k + nb * (q + off - .012 * (2 * u - 1) ** 2)
        e = np.cross(np.array(fn(.6, .5)) - np.array(fn(.4, .5)), np.array(fn(.5, .6)) - np.array(fn(.5, .4))).dot(nb)
        g_ = fn if e > 0 else (lambda u, v: fn(1 - u, v))
        return sheet(ha, g_, 12, nv, .0025, mat, edge=.0035, lift=.0008, bead=.0016)
    hs = handplate(.06, .82, .078, .0085, "armour")
    lay(ha, hs, rinceau(.050 * k, .015, 2, .0014), hs.flat(.5, .5, 0))
    handplate(.80, 1.10, .082, .0095, "frame", 4)
    M.like("HandR", "HandL", MIRROR, (Wr[0], -Wr[1], Wr[2]), bone="hand_r")

    # ================= legs =================
    LL = np.linalg.norm(An - Kn)
    gr = M.part("GreaveL", tuple(Kn), bone="calf_l")
    gv = patch(gr, Lg, -98, 98, lambda u: .070 * k - .035 * k * math.sin(math.pi * u) ** 2, lambda u: LL * .955 - .012 * math.sin(math.pi * u),
               lambda a, h, u, v: .013 * k + .009 * math.exp(-(a / 10) ** 2) + .010 * max(0, v - .84) * 3 + .004 * (1 - v), 28, 20, .0035, edge=.008, lift=.0013, bead=.0028)
    patch(gr, Lg, 100, 260, .09 * k, LL * .90, lambda a, h, u, v: .010 * k, 18, 12, .003, "polymer", edge=.004, edgemat="polymer", lift=.0006, bead=0)
    for h in (.25, .52, .78):
        s = Surf(lambda u, v, h=h: Lg.at(98 + u * 164, LL * h + (v - .5) * .020, .0135 * k))
        sheet(gr, s.fn, 18, 1, .003, "polymer", edge=0, edgemat="polymer", bead=0)
        gr.add(cut(box((.022, .028, .005), .0015, 1), [box((.012, .017, .02), .001, 1)]), s.frame(.16, .5, .002), "brass")
    lay(gr, gv, rinceau(.20 * k, .020, 5, .0022), gv.flat(.33, .50, 90))
    lay(gr, gv, rinceau(.20 * k, .020, 5, .0022), gv.flat(.67, .50, 90))
    # knee: a domed disc with a sun boss, wings and a lame either side
    kz = Kn + np.array([.0, 0, .006 * k])
    kf = Th.r(0, np.linalg.norm(Kn - Hi))
    kn_ = M.part("KneeL", tuple(Kn), bone="calf_l", bone2="thigh_l", share=.5)
    kc = T(kz[0] + kf + .034 * k, kz[1], kz[2]) @ AX["x"]
    kn_.add(lathe([(.062 * k, -.018), (.066 * k, -.016), (.061 * k, .000), (.050 * k, .010), (.034 * k, .017)], 48), kc, "armour")
    kn_.add(lathe([(.0655 * k, -.020), (.0695 * k, -.015), (.0665 * k, -.009), (.063 * k, -.012)], 48), kc, "brass")
    kn_.add(lathe([(.035 * k, .0145), (.035 * k, .020), (.031 * k, .0225), (.028 * k, .019), (.016 * k, .021), (.010 * k, .028), (0, .029)], 40), kc, "brass")
    put(kn_, rope(.033 * k, .0019, 34), kc @ T(0, 0, .021))
    for i in range(16):
        kn_.add(taper([(.037 * k, 0, .0175), (.056 * k, 0, .0075)], .0023, .0006, 5, .5), kc @ R("z", 22.5 * i), "brass")
    LT = np.linalg.norm(Kn - Hi)
    for i, (h, r0) in enumerate(((-.052, .012), (.052, .010))):
        F_ = Th
        s = patch(kn_, F_, -70, 70, LT + (h - .030) * k, LT + (h + .030) * k, lambda a, hh, u, v, i=i: .034 * k + .004 * (v if i else 1 - v) + .010 * math.exp(-(a / 40) ** 2), 18, 4, .003, "frame", edge=.004, lift=.0008, bead=.0020)
    M.like("GreaveR", "GreaveL", MIRROR, (Kn[0], -Kn[1], Kn[2]), bone="calf_r")
    M.like("KneeR", "KneeL", MIRROR, (Kn[0], -Kn[1], Kn[2]), bone="calf_r", bone2="thigh_r", share=.5)

    # trousers: full, gathered under the knee
    tr = M.part("TrousersL", tuple(Hi), skin=1, cloth="legs")
    ph2 = rg.uniform(0, 6.28, 12)
    def legcloth(u, v):
        a = 360 * u
        t = math.radians(a)
        h = lerp(.075 * k, LT + .060 * k, v)
        full = .010 + .058 * math.sin(math.pi * min(1, v * 1.02)) ** .8 * (.50 + .60 * v) + .010 * v
        gather = max(0, (v - .55) / .45)
        f = .007 * math.sin(9 * t + 2.2 * math.sin(v * 5 + ph2[0]) + ph2[1]) * gather + .006 * math.sin(4 * t + 6 * v + ph2[2]) * math.sin(math.pi * v)
        f += .007 * math.sin(14 * v + 2.0 * math.sin(t + ph2[3]) + 1.1 * math.sin(2 * t + ph2[4])) * math.sin(math.pi * v) ** .5
        inner = max(0.0, math.sin(t))  # less cloth between the legs
        return Th.at(a, h, (full * (1 - .62 * inner) + f * (1 - .5 * inner)) * k)
    sheet(tr, lambda u, v: legcloth(u, v), 64, 46, .003, "carbon", closed=True, edge=0, edgemat="carbon", bead=0, back="carbon")
    M.like("TrousersR", "TrousersL", MIRROR, (Hi[0], -Hi[1], Hi[2]), skin=1, cloth="legs")

    # boots with a turned-up point
    bo = M.part("BootL", tuple(An), bone="foot_l")
    def boot(u, v, off=.008):
        a = 360 * u
        if a > 180:
            a -= 360
        h = lerp(.004, .098 * k, v)
        tip = math.exp(-(a / 15) ** 2)
        p = Ft.at(a, h, (off + .030 * tip * (1 - v) ** 1.5) * k)
        p[2] = h + .022 * tip * (1 - v) ** 1.2 * k
        return p
    bs_ = sheet(bo, boot, 56, 18, .003, "polymer", closed=True, edge=0, edgemat="polymer", bead=0, back="polymer")
    for v0, v1, mat in ((.10, .30, "armour"), (.27, .47, "frame"), (.44, .64, "armour"), (.61, .84, "frame")):
        sheet(bo, lambda u, v, v0=v0, v1=v1: boot((lerp(-66, 66, u) / 360) % 1, lerp(v0, v1, v), .0125 + .0022 * (1 - v)), 20, 4, .002, mat, edge=.004, lift=.0008, bead=.0018, sides=(1, 1, 1, 0))
    sheet(bo, lambda u, v: boot(u, lerp(0, .10, v), .0125) - np.array([0, 0, .010 * (1 - v)]), 56, 3, .010, "rubber", closed=True, edge=0, edgemat="rubber", bead=0, back="rubber")
    lo = [boot(u, 0, .0125) - np.array([0, 0, .010]) for u in np.linspace(0, 1, 49)[:-1]]
    bmk = bmesh.new()
    bmk.faces.new([bmk.verts.new(p) for p in lo][::-1])
    bo.add(bmk, None, "rubber")
    pm = Surf(lambda u, v: boot((u - .5) * .3 % 1, v, .012))
    bo.add(ball(.0075, 12, .9), T(*boot(0, .05, .012)), "brass")
    M.like("BootR", "BootL", MIRROR, (An[0], -An[1], An[2]), bone="foot_r")

    # ================= suit under it all =================
    su = M.part("Suit", (cx, 0, z(1.2)), skin=1)
    suit(su, B, dict(Sh=Sh, El=El, Wr=Wr, Hi=Hi, Kn=Kn, neck=neck, ax=ax, L=np.linalg.norm(El - Sh)), k)

    # ================= cape =================
    ca = M.part("Cape", (cx - .1, 0, z(1.40)), cloth="cape")
    drape(ca, "cape", lambda u, v: cape_rest(z, k, cx, pins, u, v), 90, 90, .0028, .036, k)

    helmet(M, B, Hd, k, lf, rank)
    M.info_mud, M.dirt, M.chips, M.edge_reach = .16, .55, -.06, .0024
    M.lift = .0
    M.muzzles, M.fx = [], {}
    # The game wears the helmet as its own thing: each set is painted on its own sheet.
    want = os.environ.get("IMP_SET", "")
    head_ = ("Helmet", "Plume", "CheekL", "CheekR", "NeckGuard", "Veil", "Comms")
    if want:
        M.name += "_" + want.capitalize()
        M.parts = {n: p for n, p in M.parts.items() if (n in head_) == (want == "helmet")}
    return M


def cape_rest(z, k, cx, pins, u, v):
    """The cape before it hangs: gathered at the brooches and across the back of the neck, spread wide at the hem."""
    a = lerp(-122, 122, u)   # 0 behind
    t = math.radians(a)
    top = np.array([cx - .116 * k * math.cos(t) - .012 * k, .186 * k * math.sin(t), z(1.466) - .012 * abs(math.sin(t))])
    if abs(a) > 90:  # over the collarbone to the brooch
        s = (abs(a) - 90) / 32
        pin = pins[0] if a > 0 else pins[1]
        side = np.array([cx - .012 * k, math.copysign(.190 * k, a), z(1.440)])
        top = lerp(side, pin + np.array([-.014, 0, -.014]), s)
    L = z(1.46) - .15 * k
    fan = np.array([-.10 - .34 * math.cos(t * .70), .50 * math.sin(t * .66), 0]) * k
    p = top + fan * (v ** .8) + np.array([0, 0, -L * v * .97])
    return p + np.array([-math.cos(t), math.sin(t), 0]) * (.030 * math.sin(u * math.pi * 22) + .012 * math.sin(u * 51)) * min(1, v * 3)


def skirt_rest(To, z, k, cx, u, v):
    a = lerp(64, 296, u)
    t = math.radians(a)
    h = z(.985) - v * .46 * k
    r = To.r(a, max(h, z(.92))) + .020 * k
    r += (.13 * v + .020 * math.sin(u * math.pi * 26) * min(1, 2.5 * v)) * k
    return np.array([cx + r * math.cos(t), r * math.sin(t), h])


def drape(part, name, rest, nu, nv, th, hem, k):
    """Cloth: the rest shape, or its draped points if drape.py has run; a gold hem band and a vine along it."""
    f = f"{CLOTH}/{name}.npz" if CLOTH else ""
    if f and os.path.exists(f):
        G = np.load(f)["p"]  # (nv+1, nu+1, 3)
        if name == "skirt" and os.path.exists(f"{CLOTH}/cape.npz"):  # the coat stays under the cape
            from scipy.spatial import cKDTree
            c = np.load(f"{CLOTH}/cape.npz")["p"]
            c = np.stack([nd.zoom(c[..., i], 3, order=1) for i in range(3)], -1).reshape(-1, 3)
            q = G.reshape(-1, 3).copy()
            pol = lambda p: (np.arctan2(p[:, 1], p[:, 0]), np.hypot(p[:, 0], p[:, 1]))
            (ac, rc), (aq, rq) = pol(c), pol(q)
            key = lambda a, z: np.stack([np.cos(a) * .25, np.sin(a) * .25, z], 1)
            d, i = cKDTree(key(ac, c[:, 2])).query(key(aq, q[:, 2]), k=12)
            lim = np.where(d[:, 0] < .03, rc[i].min(1) - .016, 9.0)
            f_ = np.minimum(1, lim / rq)
            f_ = nd.gaussian_filter(f_.reshape(G.shape[:2]), .8)
            G = np.concatenate([G[..., :2] * f_[..., None], G[..., 2:]], -1)
    else:
        G = np.array([[rest(u, v) for u in np.linspace(0, 1, nu + 1)] for v in np.linspace(0, 1, nv + 1)])
    H, W_ = G.shape[0] - 1, G.shape[1] - 1
    part.info["grid"] = G

    def fn(u, v):
        c = [[min(max(v, 0), 1) * H], [min(max(u, 0), 1) * W_]]
        i, j = c[0][0], c[1][0]
        i0, j0 = min(int(i), H - 1), min(int(j), W_ - 1)
        a, b = i - i0, j - j0
        return (G[i0, j0] * (1 - b) + G[i0, j0 + 1] * b) * (1 - a) + (G[i0 + 1, j0] * (1 - b) + G[i0 + 1, j0 + 1] * b) * a
    s = sheet(part, fn, nu, nv, th, "fabric", edge=hem, edgemat="shell", lift=.0006, bead=.0022, beadmat="shell", back="fabric", sides=(1, 1, 0, 1))
    # a vine worked into the hem and up both edges
    mu, mv = s.metric(.5, .95)
    Lh = mu
    n = max(6, int(Lh / .10))
    lay(part, s, rinceau(Lh * .92, hem * .36, n, .0016), lambda x, y: (.5 + x / mu, 1 - hem * .52 / mv + y / mv), "brass", .0022, .6, 4)
    for sg in (0, 1):
        m1 = s.metric(.03 if sg == 0 else .97, .5)
        for a0, a1 in ((.06, .92),):
            Lv = (a1 - a0) * m1[1]
            lay(part, s, rinceau(Lv, hem * .36, max(4, int(Lv / .10)), .0016),
                lambda x, y, sg=sg, m1=m1, a0=a0, a1=a1: ((hem * .52 + y) / m1[0] if sg == 0 else 1 - (hem * .52 + y) / m1[0], (a0 + a1) / 2 + x / m1[1]), "brass", .0022, .6, 4)
    return s


def suit(part, B, q, k):
    """The layer under the plates, cut from the body's own skin: mail on the arms and hips, quilted cloth, leather gloves."""
    names = [i for i, b in enumerate(B.bones) if b.startswith(("pelvis", "spine", "breast", "belly", "clavicle", "upperarm", "lowerarm", "hand", "arm_soft", "thigh", "calf", "butt", "genital", "labia",
                                                               "index", "middle", "ring", "pinky", "thumb", "neck"))]
    ok = np.isin(B.main, names)
    F = B.tri[ok[B.tri].all(1)]
    v = B.v
    n = np.zeros_like(v)
    fn = np.cross(v[B.tri[:, 1]] - v[B.tri[:, 0]], v[B.tri[:, 2]] - v[B.tri[:, 0]])
    for i in range(3):
        np.add.at(n, B.tri[:, i], fn)
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    use = np.unique(F)
    idx = {int(a): i for i, a in enumerate(use)}
    y = np.abs(v[:, 1])
    hand = np.isin(B.main, [i for i, b in enumerate(B.bones) if b.startswith(("hand", "index", "middle", "ring", "pinky", "thumb"))])
    al = (np.stack([v[:, 0], y, v[:, 2]], 1) - q["Sh"]) @ q["ax"]
    arm = np.isin(B.main, [i for i, b in enumerate(B.bones) if b.startswith(("upperarm", "arm_soft"))])
    hips = v[:, 2] < q["Hi"][2] + .04
    off = np.where(hand, .0030, .0058) * k
    p = v + n * off[:, None]
    gen = np.isin(B.main, [i for i, b in enumerate(B.bones) if b.startswith(("genital", "labia"))])
    p[gen, 0] = np.minimum(p[gen, 0], .085 * k)
    bm = bmesh.new()
    vs = [bm.verts.new(p[a]) for a in use]
    for t in F:
        try:
            f = bm.faces.new([vs[idx[int(a)]] for a in t])
        except ValueError:
            continue
        c = v[t].mean(0)
        m = "carbon"
        if hand[t].all():
            m = "polymer"
        elif arm[t].any() or (hips[t].all() and c[2] > q["Kn"][2] + .12):
            m = "mesh"
        elif abs(al[t].mean() - q["L"]) < .05 * k and not hand[t].any() and y[t].min() > q["Sh"][1] * .9:
            m = "mesh"
        f.material_index = MI[m] + 100
    part.add(bm, None, "carbon")
    part.info["src"] = use


def helmet(M, B, Hd, k, lf, rank):
    h = M.part("Helmet", (.05 * k, 0, lf(.06)), bone="head")
    hx = Hd.o[0] + .002
    kk = k
    base, tall = .068, .226  # from the head bone: rim, tip of the dome
    RX, RY = .1195 * kk, .0985 * kk
    def prof(t):
        """Dome: straight sides, then an onion shoulder drawn up to a point."""
        r_ = (1 - t ** 2.1) ** .72 * (1 + .035 * math.sin(math.pi * min(1, t * 1.6)))
        return max(r_, .0) * (1 - .10 * t) + .035 * (t > .0) * max(0, t - .80) * 2
    def dome(u, v):
        a = 2 * math.pi * u
        t = v * .972
        r_ = ellipse(a, RX, RY, 2.15) * prof(t)
        fl = abs(math.sin(a * 9)) ** .7
        r_ *= 1 - .050 * (1 - fl) * math.sin(math.pi * min(1, max(0, (t - .10) / .85))) ** .6
        return (hx - .010 * t + r_ * math.cos(a), r_ * math.sin(a), lf((base + (tall - base) * (t ** .92)) * kk))
    d = sheet(h, dome, 126, 20, .003, closed=True, edge=0, bead=0)
    # gold band round the rim with a vine, a finial with a socket for the plume
    def band(u, v):
        a = 2 * math.pi * u
        r_ = ellipse(a, RX + .004, RY + .004, 2.15) + .0015 * math.sin(math.pi * v)
        return (hx + r_ * math.cos(a), r_ * math.sin(a), lf((base - .006 + .032 * v) * kk))
    bd = sheet(h, band, 96, 4, .003, "frame", closed=True, edge=.0045, lift=.0012, bead=.0022)
    lay(h, bd, rinceau(.64 * k, .0085, 30, .0013), lambda x, y: ((x / .70 / k) % 1.0 * .9999 if abs(x) < .36 * k else .5, .5 + y / .032))
    tip = (hx - .010, 0, lf(tall * kk) - .006)
    h.add(lathe([(.018, -.010), (.020, -.004), (.014, .004), (.008, .010), (.011, .017), (.0125, .022), (.010, .027), (.005, .033), (.0035, .050), (.0052, .054), (.0030, .060), (.0008, .078), (0, .079)], 28), T(*tip), "brass")
    # front plate: crown over the brow, blue stone, plume holder
    fm = bd.frame(0.0, .5, .002)
    pts = [(-.030, -.016), (.030, -.016), (.034, .004), (.022, .030), (.010, .042), (0, .056), (-.010, .042), (-.022, .030), (-.034, .004)]
    h.add(moved(prism(pts, .004, .0012, 2), R("x", -90)), fm @ T(0, .002, .003) @ R("x", -7), "brass")
    put(h, crown(.046, .004), fm @ T(0, -.008, .006) @ R("x", -7))
    pl = M.part("Plume", (hx + RX, 0, lf(.15)), bone="head")
    pp = fm @ T(0, .050, .006) @ R("x", -90)
    pl.add(lathe([(.0045, -.030), (.0065, -.018), (.0050, -.006), (.0085, .010), (.0100, .020), (.0085, .022), (0, .016)], 20), pp, "brass")
    pl.add(ball(.0070, 12, 1.2), pp @ T(0, -.007, 0), "glass")
    big = 1.35 if rank != "line" else 1.0
    for i, (tilt, roll, L_, w_) in enumerate(((0, 0, .150, .017), (-6, 13, .128, .015), (-6, -13, .128, .015), (4, 24, .100, .012), (4, -24, .100, .012))):
        put(pl, feather(L_ * big, w_ * big, 5 + i), pp @ T(0, 0, .012) @ R("x", -roll) @ R("y", 0) @ R("z", 90) @ R("y", tilt - 8))
    # peak
    def peak(u, v):
        a = math.radians(lerp(-66, 66, u))
        r_ = ellipse(a, RX + .003, RY + .003, 2.15) + (.046 * math.cos(a * 1.25) ** .8 + .006) * v * kk
        return (hx + r_ * math.cos(a), r_ * math.sin(a), lf((base + .004) * kk) - .020 * v ** 1.3 * kk + .010 * (a / 1.15) ** 2 * v * -1)
    sheet(h, lambda u, v: peak(1 - u, v), 26, 6, .003, back="frame", edge=.006, lift=.0010, bead=.0026, sides=(1, 1, 0, 1))
    # nose bar sliding in its bracket, ending in a leaf
    x0 = hx + RX + .014 * kk
    nose = Hd.at(0, -.005 * kk, 0)[0]
    P = [(hx + RX + .008, 0, lf(.108 * kk)), (x0 - .004, 0, lf(.085 * kk)), (x0 + .004, 0, lf(.050 * kk)), (nose + .014, 0, lf(.018 * kk))]
    h.add(taper([P[0], P[1], P[2], P[3]], .0080, .0065, 8, .5, [(1, 0, 0)] * 4), None, "brass")
    lm = T(nose + .016, 0, lf(.004 * kk)) @ R("y", 90 + 6)
    lf_pts = [(0, -.030), (.011, -.016), (.0135, .000), (.010, .012), (.004, .020), (-.004, .020), (-.010, .012), (-.0135, .0), (-.011, -.016)]
    h.add(moved(prism(lf_pts, .0035, .001, 2), R("x", -90)), lm @ R("z", 90) @ S(.72, .8, 1), "brass")
    h.add(taper([(p[0], p[1], .002) for p in [tuple(q) for q in lf_pts + lf_pts[:2]]], .0014, .0014, 5), lm @ R("z", 90) @ S(.72, .8, 1), "brass")
    h.add(box((.012, .022, .012), .003, 2), T(P[1][0] - .001, 0, P[1][2] + .003), "brass")
    # cheek plates on hinges
    cheeks = M.part("CheekL", (hx, .09, lf(.03)), bone="head")
    def cheek(u, v):
        a = lerp(38 + 9 * (1 - v) ** 2 + 10 * max(0, .35 - v), 108 - 16 * (1 - v) ** 1.5, u)
        hh = lerp(-.078, .066, v) * kk
        return Hd.at(a, hh, (.0155 + .007 * math.sin(math.pi * u) + .004 * (1 - v)) * kk)
    cs = sheet(cheeks, cheek, 18, 18, .003, edge=.006, lift=.0011, bead=.0024)
    put(cheeks, boss(.015, .008) + rope(.0145, .0014, 22), cs.frame(.52, .60, .002))
    lay(cheeks, cs, rinceau(.060 * k, .012, 2, .0015), cs.flat(.48, .24, 70))
    for u in (.35, .7):
        cheeks.add(cyl(.0035, .018, .0008, 12), cs.frame(u, .985, .002) @ AX["x"], "brass")
    M.like("CheekR", "CheekL", MIRROR, (hx, -.09, lf(.03)), bone="head")
    # neck guard: lames flaring to the shoulders
    ng = M.part("NeckGuard", (hx - .1, 0, lf(.0)), bone="head")
    for i in range(4):
        def ng_(u, v, i=i):
            a = lerp(99 + 1.5 * i, 261 - 1.5 * i, u)
            hh = (base + .004 - .0275 * i - .036 * (1 - v)) * kk
            r_ = ellipse(math.radians(a), RX + .002, RY + .002, 2.15) + (.003 + .0022 * i * (1 + .10 * i) + .0045 * (1 - v)) * kk
            return (hx + r_ * math.cos(math.radians(a)), r_ * math.sin(math.radians(a)), lf(hh))
        s = sheet(ng, ng_, 28, 4, .0026, "armour" if i % 2 == 0 else "frame", edge=.0035, lift=.0008, bead=.0020, sides=(1, 1, 1, 0))
        for j in range(9):
            ng.add(ball(.0021, 7, .6), s.frame(.05 + .9 * j / 8, .55, .0003), "brass")
    # mail veil over the lower face, hung from the cheek plates
    ve = M.part("Veil", (hx + .1, 0, lf(-.03)), bone="head", bone2="neck_01", share=.25)
    def veil(u, v):
        a = lerp(-62, 62, u)
        c_ = math.cos(math.radians(a * 1.35))
        hh = lerp(-.112, -.004 - .012 * c_ + .006 * abs(a) / 62, v) * kk
        return Hd.at(a, max(hh, -.095 * kk), (.0085 + .0025 * math.sin(a * .35 + 4 * v) + .010 * (1 - v) ** 2) * kk) * np.array([1, 1, 0]) + np.array([0, 0, lf(hh)])
    sheet(ve, veil, 34, 18, .0022, "mesh", edge=.0035, edgemat="brass", lift=.0006, bead=.0014, inside=False)
    # sight and comms unit at the right temple
    e = M.part("Comms", (hx + .05, -.10, lf(.05)), bone="head")
    a = -74
    m = Surf(lambda u, v: Hd.at(a + (u - .5) * 12, (.030 + (v - .5) * .03) * kk, .026 * kk)).frame(.5, .5)
    e.add(cyl(.0165, .016, .003, 28), m @ T(0, 0, .002), "frame")
    e.add(lathe([(.0125, 0), (.0125, .004), (.010, .005), (0, .005)], 24), m @ T(0, 0, .010), "brass")
    e.add(lathe([(.006, 0), (.0045, .002), (0, .0025)], 20), m @ T(0, 0, .015), "glow")
    e.tube([tuple(m @ Vector(p)) for p in ((0, -.012, .004), (.004, -.040, .006), (-.010, -.075, .004), (-.03, -.10, -.01))], .0035, "cable", 8, ribs=.004)
