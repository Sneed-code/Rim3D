"""The Concord's armour as sneed's pictures show it (docs/design/imperial.md): IMP_SUIT=Guard (city guard) or Cataphract (elite, bulky, taller).

Everything is a wearable piece for any pawn: IMP_SET=helmet | torso | limbs | cloth keeps one sheet's worth. x forward, y left, z up, metres, on the
game's own body in its rest pose. Hard plates come from relief.py. Parts carry the bones they ride on; dress.py and the game export read them.
"""
import os
from relief import *
from janissary import suit as skin_suit

BODY = os.environ.get("IMP_BODY", "/home/user/work/Male.npz")
SUIT = os.environ.get("IMP_SUIT", "Guard")
KIND = os.environ.get("IMP_HEAD", "")  # a cataphract's helmet: "" gunner | Blade | Rifle | Captain | Breacher (only the helmets vary)
HELM = os.environ.get("IMP_HELM", "")
IVORY, RED, NAVY, GOLD = (196, 184, 158), (112, 22, 24), (30, 38, 58), (136, 108, 64)
PAL = {
    "armour": dict(scan="PaintedMetal004", tile=0.45, tint=IVORY, detail=0.9, rough=0.52, rvar=0.8, paint=1, bump=0.00012),
    "shell": dict(scan="PaintedMetal009", tile=0.40, tint=RED, detail=0.9, rough=0.48, rvar=0.8, paint=1, bump=0.00012),
    "frame": dict(scan="PaintedMetal004", tile=0.40, tint=NAVY, detail=0.9, rough=0.50, rvar=0.8, paint=1, bump=0.00012),
    "brass": dict(scan="Metal048A", tile=0.20, tint=GOLD, detail=1.0, rough=0.38, rvar=0.9, metal=1, bump=0.00005),
    "steel": dict(scan="Metal012", tile=0.22, tint=(104, 102, 99), detail=1.0, rough=0.42, metal=1, bump=0.00006),
    "gun": dict(scan="Metal012", tile=0.20, tint=(48, 48, 50), detail=1.0, rough=0.46, metal=1, bump=0.00006),
    "alloy": dict(scan="Metal012", tile=0.15, tint=(70, 64, 58), detail=1.0, rough=0.45, metal=1, bump=0.00004),
    "chrome": dict(scan="Metal032", tile=0.2, tint=(100, 74, 56), detail=0.9, rough=0.36, metal=1, bump=0.00004),
    "rubber": dict(scan="Rubber004", tile=0.18, tint=(27, 26, 26), detail=0.8, rough=0.74, bump=0.0002),
    "cable": dict(scan="Rubber001", tile=0.10, tint=(30, 70, 104), detail=0.7, rough=0.5, bump=0.0001),
    "carbon": dict(scan="Fabric062", tile=0.14, tint=(36, 34, 34), detail=1.0, rough=0.92, bump=0.0006),
    "polymer": dict(scan="Leather026", tile=0.18, tint=(58, 45, 36), detail=1.0, rough=0.62, bump=0.0005),
    "fabric": dict(scan="Fabric045", tile=0.09, tint=(104, 18, 22), detail=1.0, rough=0.94, bump=0.0006),
    "mesh": dict(scan="Fabric061", tile=0.06, tint=(150, 112, 56), detail=1.0, rough=0.62, metal=0.25, bump=0.0005),
    "soot": dict(scan="Fabric026", tile=0.08, tint=(150, 134, 100), detail=0.9, rough=0.95, bump=0.0004),
    "glass": dict(scan="Metal032", tile=1.0, tint=(14, 17, 22), detail=0.1, rough=0.12, rvar=0.05, bump=0.0),
    "glow": dict(scan="Metal032", tile=1.0, tint=(150, 205, 240), detail=0.1, rough=0.2, rvar=0.1, bump=0.0, emit=(120, 200, 255)),
    "lamp": dict(scan="Metal032", tile=1.0, tint=(230, 140, 40), detail=0.1, rough=0.12, rvar=0.05, bump=0.0, emit=(255, 128, 20)),
    "stencil": (52, 46, 40),
    "patina": (92, 72, 54),
    "soil": (74, 58, 42),
}
HEAD = ("Helmet", "Crest")
G_AT = [None]


def fr(x, y, z, yaw=0, pitch=0, roll=0):
    """A place looking forward: z out along the wearer's front, x to the viewer's right, y up; yaw turns to the wearer's left, pitch up."""
    return T(x, y, z) @ R("z", yaw) @ R("y", -pitch) @ Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))) @ R("z", roll)


def slab(part, m, pts, th, mat="armour", **k):
    """A flat worn plate standing on a place."""
    return rel(part, plane(m), pts, th, mat, **k)


def lens(part, m, r, mat="glow", ring="gun", h=.014):
    part.add(lathe([(r * 1.32, -.012), (r * 1.36, h * .5), (r * 1.22, h), (r * 1.02, h), (r * 1.0, h * .55)], 30), m, ring)
    part.add(lathe([(r * 1.02, h * .5), (r * .7, h * .85), (0, h * 1.0)], 24), m, mat)
    for i in range(5):
        a = math.radians(72 * i + 20)
        part.add(cyl(r * .10, .003, .0004, 6), m @ T(r * 1.20 * math.cos(a), r * 1.20 * math.sin(a), h), "steel", smooth=False)


def lit(part, m, w, h, n=5, mat="glow"):
    """A sunk window with glowing bars in a steel frame."""
    part.add(cut(box((w, h, .010), .002, 2), [box((w * .82, h * .72, .02), .001, 1)]), m, "gun")
    part.add(box((w * .84, h * .74, .003), 0, 1), m @ T(0, 0, -.001), "glass")
    for i in range(n):
        part.add(box((w * .70 / n * .62, h * .56, .004), .0006, 1), m @ T(w * .74 * ((i + .5) / n - .5), 0, .001), mat)


def shape(rows, k=1.0, s=(1, 1)):
    return [(r[0], r[1] * s[0], r[2], r[3] * s[0], r[4] * s[1]) + tuple(r[5:]) for r in rows]


def build():
    B = Body(BODY)
    M = Model(f"Concord{SUIT}")
    M.body, M.palette = B, PAL
    cat = SUIT == "Cataphract"
    b = lambda n: B.bone(n)
    Sh, El, Wr, Hi, Kn, An = (np.array(b(n)) for n in ("upperarm_l", "lowerarm_l", "hand_l", "thigh_l", "calf_l", "foot_l"))
    sx, sy = (1.40, 1.26) if cat else (1.0, 1.0)

    # ================= trunk =================
    C = Shell(shape([(1.02, .030, 0, .118, .152, 2.4), (1.10, .035, 0, .128, .158, 2.5), (1.18, .038, 0, .150, .182, 2.6), (1.27, .038, 0, .168, .202, 2.7), (1.35, .028, 0, .160, .204, 2.7), (1.42, .012, 0, .132, .186, 2.6),
                     (1.48, .006, 0, .104, .145, 2.4)], s=(sx, sy)))
    c = M.part("Chest", (0, 0, 1.25), bone="spine_03")
    C.tube(c, 1.02, 1.47, "rubber", -.012, 56, ribs=13, amp=.006)
    f = C.map(0, 1.28)
    w = 1.22 if cat else 1.0
    half = [(0, -.115), (.105 * w, -.115), (.165 * w, -.080), (.222 * w, -.060), (.238 * w, -.010), (.205 * w, .030), (.160 * w, .070), (.142 * w, .135), (.120 * w, .160), (0, .160)]
    vents = [aff.translate(aff.rotate(rect(-.006, -.026, .006, .026), -28), sg * (.150 * w + i * .021), -.050) for sg in (-1, 1) for i in range(3)]
    if cat:
        gr = [[(-.21, -.02), (-.13, -.075), (0, -.088), (.13, -.075), (.21, -.02)], [(-.12 * w, .160), (-.105 * w, .085), (-.150 * w, .045)], [(.12 * w, .160), (.105 * w, .085), (.150 * w, .045)]]
    else:
        gr = [[(-.03, .16), (-.055, .02), (-.12, -.04), (-.225, -.03)], [(.03, .16), (.055, .02), (.12, -.04), (.225, -.03)], [(0, -.115), (0, -.045), (-.055, .02)], [(0, -.045), (.055, .02)]]
    rel(c, f, chamfer(mirror(half), .012), .014 if cat else .009, "armour", bv=.0050, grooves=gr, gw=.0030, gd=.0026, fields=[(v, -.007, "gun", .002) for v in vents], back=.020,
        rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.090 * w, -.100), (.150 * w, -.072), (.222 * w, -.040), (.205 * w, .015), (.150 * w, .062), (.132 * w, .125))], rr=.0052)
    # second plates standing on the first
    pan = [(.030, .105), (.105, .128), (.118, .062), (.150, .020), (.095, -.004), (.034, .012)] if not cat else [(.075, -.030), (.200, .000), (.245, -.012), (.205, -.052), (.140, -.068), (.075, -.078)]
    for s in (-1, 1):
        g_ = Polygon(chamfer([(s * x * w, y) for x, y in pan], .008))
        rel(c, C.map(0, 1.28, .014 if cat else .009), g_, .0045, "armour", bv=.0025, back=.003, rivets=[(s * pan[i][0] * w * .93, pan[i][1] * .9) for i in (1, 3)], rr=.0036, holes=[v for v in vents] if cat else (), grooves=[[(s * .06 * w, .10), (s * .075 * w, .0)]] if not cat else ())
    # the badge
    if cat:
        emb(c, f, 0, .020, orbit(.054), .014, .006)
        emb(c, f, 0, .018, [Polygon([(0, .017), (.010, 0), (0, -.017), (-.010, 0)])], .019, .004, "shell")
    else:
        emb(c, f, .0, .066, orbit(.028), .009, .006)
    # belly: lames in a barrel, the under-suit's bellows between
    nl = 3
    for i in range(nl):
        z1 = 1.172 - .046 * i
        fb = C.map(0, z1 - .026, (.012 if cat else .003) - .004 * i)
        hw = (.150 - .012 * i) * w
        rel(c, fb, chamfer([(-hw, -.020), (-hw * .55, -.031), (hw * .55, -.031), (hw, -.020), (hw * .96, .026), (-hw * .96, .026)], .007), .008, "armour", bv=.003, back=.012, rivets=[(-hw * .88, .002), (hw * .88, .002)],
            grooves=[[(-hw * .5, -.03), (-hw * .42, .026)], [(hw * .5, -.03), (hw * .42, .026)]] if i != 1 else ())
    for s in (-1, 1):  # flank hoses and side plates
        q = Side(c, s)
        for j, a in enumerate((58, 70, 82)):
            hose(q, [tuple(C.at(a + 4 * k_, z_, .008)) for k_, z_ in ((0, 1.035), (.6, 1.08), (.5, 1.13), (0, 1.175))], .0095 if j != 1 else .012, "rubber" if j != 1 else "chrome", .008)
        fs = C.map(100, 1.205)
        rel(q, fs, chamfer([(-.050, -.060), (.055, -.045), (.060, .040), (-.045, .030)], .010), .008, "armour" if cat else "frame", back=.012, rivets=.05, rin=.009)
    # back plate
    fb = C.map(180, 1.28)
    rel(c, fb, chamfer(mirror([(0, -.130), (.12 * w, -.120), (.205 * w, -.060), (.190 * w, .040), (.135 * w, .150), (0, .160)]), .012), .010, "armour", bv=.004, back=.016, rivets=.09, rin=.012)
    # ---- gorget: a tall open collar ----
    gt = 1.570 if cat else 1.512
    Gg = Shell([(1.440, .012, 0, .150 * (1.22 if cat else 1), .165 * (1.14 if cat else 1), 2.3), (1.480, .018, 0, .146 * (1.14 if cat else .94), .142 * (1.12 if cat else .96), 2.2),
                (1.60, .030, 0, .150 * (1.12 if cat else .84), .128 * (1.12 if cat else .90), 2.1)], smooth=.6)
    g = M.part("Gorget", (0, 0, 1.47), bone="spine_03")
    kc = Gg.map(0, 1.50).k
    hg = gt - 1.50
    top = lambda x: hg - (.018 if cat else .012) * math.exp(-(x / .045) ** 4) + .016 * min(1, abs(x) / .22) ** 2
    L_ = math.pi * kc * .985
    xs = np.linspace(-L_, L_, 61)
    out = [(x, -.050 + .012 * math.cos(x / kc)) for x in xs] + [(x, top(x)) for x in xs[::-1]]
    slits = [rect(-.0035 + x, -.020, .0035 + x, .018) for x in ((-.0275, -.0165, -.0055, .0055, .0165, .0275) if cat else ())]
    rel(g, Gg.map(0, 1.50), out, .012 if cat else .008, "armour", bv=.0042, back=.006, two=True, fields=[(q, -.008, "gun", .001) for q in slits] + [(LineString([(x, top(x) - .014) for x in xs]).buffer(.0016), -.002, None)],
        grooves=[[(s * .115, -.05), (s * .105, .08)] for s in (-1, 1)], rivets=[(x, -.026) for x in np.linspace(-.20, .20, 8)], rr=.0045, step=.014)
    Shell([(1.42, .010, 0, .080, .085, 2.1), (1.50, .022, 0, .075, .074, 2.1), (1.60, .040, 0, .078, .068, 2.1)]).tube(g, 1.42, 1.60, "rubber", 0, 40, ribs=9, amp=.005)
    if cat:  # two fat hoses from the collar down into the chest
        for s in (-1, 1):
            q = Side(g, s)
            p = lambda a, z_, o: tuple(C.at(a, z_, o))
            hose(q, [tuple(Gg.at(40, 1.545, .010)), tuple(Gg.at(44, 1.535, .040)), p(39, 1.445, .052), p(37, 1.400, .042), p(35, 1.375, .012)], .0165, "rubber", .011)
            q.add(lathe([(.026, -.004), (.028, .006), (.024, .014), (.017, .016)], 24), on(C.map(35, 1.375), 0, 0, .012), "steel")
    pack(M, C, cat)
    shoulders(M, C, Sh, cat, w)
    if not cat:
        harness(M, C)
    belt(M, cat)
    arms(M, B, Sh, El, Wr, cat)
    legs(M, Hi, Kn, An, cat)
    helmet(M, cat)
    cloth(M, cat)
    u = M.part("Under", (0, 0, 1), skin=1)
    Fa = np.linalg.norm(El - Sh)
    skin_suit(u, B, dict(Sh=Sh, ax=(El - Sh) / Fa, L=Fa, Hi=Hi, Kn=Kn), 1.0)
    for f_ in u.bm.faces:
        if f_.material_index in (MI["mesh"], MI["mesh"] + 100):
            f_.material_index += MI["carbon"] - MI["mesh"]
        if f_.material_index in (MI["polymer"], MI["polymer"] + 100):
            f_.material_index += MI["rubber"] - MI["polymer"]
    M.info_mud, M.dirt, M.chips, M.edge_reach, M.lift = .20, .95, .02, .0030, 0
    M.muzzles, M.fx, M.grit = [], {}, 1.0
    if cat:
        M.decals = [("IV", "GreaveL", tuple(np.array(G_AT[0]) + (0, 0, -.02)), "x", .020), ("EXT-VENT", "Pack", (-.36, .0, 1.475), "-x", .012)]
    else:
        M.decals = [("PLASTEEL", "GreaveL", tuple(np.array(G_AT[0]) + (.006, 0, .055)), "x", .010), ("COMP-IV", "GreaveL", tuple(np.array(G_AT[0]) + (.006, 0, .043)), "x", .010),
                    ("EXT-02", "Gorget", tuple(np.array(Gg.at(8, 1.492, .008))), "x", .009), ("EXT-VENT", "ThighL", tuple(np.array(Hi) + (.115, .03, -.31)), "x", .009), ("C-117", "Chest", tuple(C.at(24, 1.36, .009)), "x", .010)]
    M.worn = dict(scale=1.09 if cat else 1.0, sole=.055 if cat else .022, arm=.050 if cat else .012, leg=.030 if cat else .008)
    M.sets = {"helmet": [n for n in M.parts if n in HEAD], "cloth": [n for n in M.parts if M.parts[n].info.get("cloth")]}
    M.sets["limbs"] = [n for n in M.parts if n[:-1] in ("UpperArm", "Elbow", "Vambrace", "Hand", "Thigh", "Knee", "Greave", "Boot") or n.startswith("Fing")]
    M.sets["torso"] = [n for n in M.parts if not any(n in M.sets[k] for k in ("helmet", "cloth", "limbs"))]
    want = os.environ.get("IMP_SET", "")
    if want:
        M.name += "_" + want.capitalize() + (KIND if want == "helmet" else "")
        M.parts = {n: p for n, p in M.parts.items() if n in M.sets[want]}
    return M


def pack(M, C, cat):
    p = M.part("Pack", (-.2, 0, 1.35), bone="spine_03")
    x0 = float(C.at(180, 1.32)[0])
    if cat:  # a square reactor between two round tanks
        p.add(loft([(-.02, .150, 1.17, 1.50, 5), (.05, .165, 1.16, 1.52, 5), (.13, .150, 1.18, 1.50, 5), (.16, .120, 1.21, 1.47, 5)], 32, 5, sub=3), T(x0 - .02, 0, 0) @ S(-1, 1, 1), "armour")
        m = fr(x0 - .185, 0, 1.34, 180)
        slab(p, m, chamfer([(-.095, -.115), (.095, -.115), (.095, .115), (-.095, .115)], .022), .010, "armour", trim=.012, triml=.003, trimmat="brass", rivets=.05, rin=.006, rr=.003,
             fields=[(rect(-.055, -.075 + .022 * i, .055, -.063 + .022 * i), -.007, "gun") for i in range(7)])
        for s in (-1, 1):
            q = Side(p, s)
            o = (x0 - .070, .245, 1.540)
            q.add(lathe([(0, -.115), (.045, -.108), (.078, -.082), (.095, -.040), (.099, 0), (.095, .040), (.078, .082), (.050, .104), (.046, .100), (0, .100)], 44), T(*o) @ R("z", 24) @ AX["x"], "armour")
            for z_ in (-.045, .040):
                q.add(lathe([(.094, -.007), (.1005, -.005), (.1005, .005), (.094, .007)], 44), T(*o) @ R("z", 24) @ AX["x"] @ T(0, 0, z_), "armour")
            q.add(lathe([(.045, .098), (.040, .106), (.036, .092), (0, .090)], 30), T(*o) @ R("z", 24) @ AX["x"], "gun")
            q.add(lathe([(.045, -.106), (.040, -.114), (.034, -.100), (0, -.098)], 30), T(*o) @ R("z", 24) @ AX["x"], "gun")
            q.add(box((.10, .14, .07), .012, 2), T(x0 - .07, .15, 1.500), "frame")
            hose(q, [(x0 - .12, .12, 1.22), (x0 - .10, .20, 1.17), (x0 + .02, .235, 1.18), (x0 + .09, .220, 1.24)], .015, "rubber", .011)
            q.add(box((.09, .035, .014), .003, 2), T(x0 - .075, .065, 1.527), "polymer")
        return
    # the guard's: one navy drum across the shoulders, a frame, a watching camera
    p.box((.075, .24, .24), (x0 - .035, 0, 1.33), "frame", .012, 3)
    slab(p, fr(x0 - .072, 0, 1.31, 180), chamfer([(-.095, -.09), (.095, -.09), (.095, .085), (-.095, .085)], .016), .007, "frame", rivets=.045, fields=[(rect(-.06, -.05 + .02 * i, .06, -.04 + .02 * i), -.005, "gun") for i in range(5)])
    y1 = .235
    p.lathe([(0, -y1), (.040, -y1), (.044, -y1 + .010), (.058, -y1 + .012), (.063, -y1 + .020), (.063, -.150), (.066, -.146), (.066, -.128), (.063, -.124), (.063, .124), (.066, .128), (.066, .146), (.063, .150), (.063, y1 - .020),
             (.058, y1 - .012), (.044, y1 - .010), (.040, y1), (0, y1)], (x0 - .085, 0, 1.468), "y", "frame", 48)
    for s in (-1, 1):
        q = Side(p, s)
        q.add(lathe([(.0635, -.012), (.072, -.010), (.072, .008), (.0635, .010)], 44), T(x0 - .085, y1 - .022, 1.468) @ AX["y"], "steel")
        for i in range(6):
            q.add(box((.082 * math.cos(math.radians(-50 + 20 * i)), .008, .006), .0015, 1), T(x0 - .085, y1 + .001, 1.468 + .011 * (i - 2.5)), "gun")
        for y in (.03, .085):
            q.add(lathe([(.0632, -.004), (.0655, -.003), (.0655, .003), (.0632, .004)], 40), T(x0 - .085, y, 1.468) @ AX["y"], "steel")
        hose(q, [(x0 - .06, .10, 1.24), (x0 - .06, .17, 1.20), (x0 + .02, .195, 1.19), (x0 + .08, .185, 1.22)], .011, "rubber", .009)
    # camera on a post, over the left shoulder
    p.box((.016, .030, .060), (x0 - .060, .165, 1.550), "steel", .003)
    p.box((.030, .050, .014), (x0 - .060, .165, 1.532), "gun", .003)
    p.box((.095, .078, .058), (x0 - .050, .165, 1.600), "gun", .010, 3)
    p.box((.070, .084, .012), (x0 - .055, .165, 1.606), "steel", .003)
    p.box((.080, .060, .010), (x0 - .050, .165, 1.632), "gun", .003)
    m = fr(x0 - .002, .165, 1.602)
    lens(p, m @ T(-.016, -.004, 0), .011, "lamp", "steel", .008)
    for y in (.012, -.012):
        lens(p, m @ T(.020, y, 0), .006, "lamp", "steel", .006)


def shoulders(M, C, Sh, cat, w):
    for s, sd in ((1, "l"), (-1, "r")):
        p = Side(M.part("Pauldron" + sd.upper(), (Sh[0], Sh[1] * s, Sh[2]), bone="clavicle_" + sd, bone2="upperarm_" + sd, share=.35), s)
        if cat:
            c0, rad, hw = (.025, .240, 1.365), (.215, .190, .205), 1.0
            half = [(0, -.225), (.085, -.222), (.215, -.205), (.300, -.150), (.318, -.040), (.290, .070), (.215, .160), (.110, .195), (0, .205)]
            col, tr = "armour", .026
        else:
            c0, rad, hw = (.020, .208, 1.360), (.152, .140, .152), 1.0
            half = [(0, -.170), (.050, -.170), (.070, -.140), (.155, -.132), (.212, -.085), (.214, .010), (.160, .100), (.080, .136), (0, .142)]
            col, tr = ("shell" if s > 0 else "armour"), .017
        e = ell(c0, rad, (.16, .79, .59), (0, -.6, .8))
        p.add(ball(1, 28), T(*c0) @ S(*[q * (.80 if cat else .86) for q in rad]), "rubber")
        rel(p, e, chamfer(mirror(half), .014), .014 if cat else .010, col, bv=.0045, trim=tr, triml=.0055, back=.010, two=True, rivets=.062 if cat else .048, rin=tr / 2, rr=.0056 if cat else .0044, rmat="brass",
            grooves=[[(-.10, half[0][1]), (-.085, -.02)], [(.10, half[0][1]), (.085, -.02)]] if s < 0 or cat else ())
        lft = .014 if cat else .010
        if cat:
            for q in sun(.088):
                emb(p, e, 0, -.030, [q], lft, .0034, "shell")
            emb(p, e, 0, -.030, [Point(0, 0).buffer(.030, 10).difference(Point(0, 0).buffer(.023, 10))], lft, .003, "brass")
        elif s > 0:
            emb(p, e, 0, -.008, orbit(.056), lft, .0040)
        else:
            slab(p, on(e, .055, .03, lft), chamfer([(-.018, -.026), (.018, -.026), (.018, .026), (-.018, .026)], .006), .007, "frame", rivets=[(0, .014), (0, -.014)], back=.004)
        # the lame under it
        e2 = ell(c0, [q + (.004 if cat else .003) for q in rad], (.16, .79, .59), (0, -.6, .8))
        if cat:
            o2 = [(-.205, -.165), (-.185, -.262), (-.070, -.300), (.070, -.300), (.185, -.262), (.205, -.165), (.09, -.19), (-.09, -.19)]
        else:
            o2 = [(-.135, -.105), (-.118, -.176), (-.050, -.208), (.050, -.208), (.118, -.176), (.135, -.105), (.05, -.13), (-.05, -.13)]
        rel(p, e2, chamfer(o2, .008), .007, "shell" if not (s < 0 and not cat) else "shell", bv=.003, trim=.013 if cat else .009, triml=.004, back=.006, two=True, rivets=[(x, -.225 if cat else -.160) for x in (-.12 * hw * (1 if cat else .75), .12 * (1 if cat else .75))], rr=.0045)
        # the upright arch at the neck side
        R1, R2 = (.186, .150) if cat else (.116, .094)
        yy, zz = (.150, 1.375) if cat else (.118, 1.372)
        P = []
        for a in np.linspace(-14, 194, 33):
            t = math.radians(a)
            P.append((R1 * math.cos(t), R1 * 1.06 * math.sin(t)))
        for a in np.linspace(194, -14, 33):
            t = math.radians(a)
            P.append((R2 * math.cos(t), R2 * 1.04 * math.sin(t)))
        m = Matrix(((-1, 0, 0, .022), (0, -.22, .975, yy), (0, .975, .22, zz), (0, 0, 0, 1)))
        for q, sg in ((m, 1),):
            slab(p, q, P, .016 if cat else .010, "brass", bv=.004, rivets=.055 if cat else .045, rin=.010, rr=.0046, back=.020, two=True, nick=.6)
        # the chest-corner disc and its strap
        cm = on(C.map(46 if cat else 50, 1.395), 0, 0, .006)
        if cat:
            hub(p.p and Side(M.parts["Chest"], s), cm, .043, .030, "steel", "gun", False)
            Side(M.parts["Chest"], s).add(lathe([(.030, .018), (.034, .036), (.028, .042), (.020, .034), (0, .036)], 30), cm, "brass")
            for a in (45, 135):
                Side(M.parts["Chest"], s).add(box((.046, .008, .006), .0015, 1), cm @ T(0, 0, .037) @ R("z", a), "gun")


def harness(M, C):
    """The guard's straps over the shoulders, the sash, the field link on the chest."""
    c = M.part("Harness", (0, 0, 1.3), bone="spine_03")
    for s in (-1, 1):
        q = Side(c, s)
        A = [(6 + 0, 0, 0)]
        ang = [(30, 1.330, .016), (29, 1.375, .017), (33, 1.420, .018), (52, 1.462, .020), (100, 1.476, .018), (138, 1.462, .014), (152, 1.420, .014)]
        P = [tuple(C.at(a, z_, o)) for a, z_, o in ang]
        N = [tuple(np.array(C.at(a, z_, o + .02)) - np.array(C.at(a, z_, o))) if i < 3 or i > 5 else (0, 0, 1) for i, (a, z_, o) in enumerate(ang)]
        strap(q, P, N, .036, .005, "polymer")
        f = C.map(29.5, 1.372)
        buckle(q, on(f, 0, 0, .023), .046, .036)
        buckle(q, on(f, 0, -.046, .021), .042, .022)
        # ivory pads on the shoulder run
        f2 = C.map(52, 1.466)
        slab(q, T(*np.array(C.at(56, 1.468, .026))) @ R("z", 0) @ R("x", -12) @ R("y", 16), chamfer([(-.030, -.024), (.030, -.024), (.030, .024), (-.030, .024)], .007), .007, "armour", rivets=[(-.02, 0), (.02, 0)], back=.006,
             fields=[(rect(-.010, .006, .010, .011), .0004, "shell", .0004)])
    # sash: over the right shoulder, down to the left hip, folded cloth
    ang = [(-155, 1.44), (-105, 1.482), (-60, 1.470), (-38, 1.40), (-22, 1.32), (2, 1.23), (30, 1.14), (52, 1.07), (70, 1.02)]
    from scipy.interpolate import CubicSpline
    t = np.arange(len(ang))
    CS = CubicSpline(t, np.array([tuple(C.at(a, z_, .018 if i > 2 else .030)) for i, (a, z_) in enumerate(ang)]))
    NS = CubicSpline(t, np.array([np.array(C.at(a, z_, .05)) - np.array(C.at(a, z_, 0)) if i > 2 else (0, 0, .05) for i, (a, z_) in enumerate(ang)]))
    L = float(np.sum(np.linalg.norm(np.diff(CS(np.linspace(0, 8, 200)), axis=0), axis=1)))
    def sash(x, y):
        x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
        q = np.clip(.5 - y / L, 0, 1) * 8
        p, n = CS(q), NS(q)
        n = n / np.linalg.norm(n, axis=-1, keepdims=True)
        d = CS(q, 1)
        d /= np.linalg.norm(d, axis=-1, keepdims=True)
        sd = np.cross(n, d)  # viewer's right when y runs up the sash
        fold = .0055 * np.sin(x * 150 + np.sin(y * 9) * 1.3) + .003 * np.sin(x * 330 + y * 14)
        return p + sd * x[..., None] * -1 + n * fold[..., None]
    sash.k = 1
    a, b_ = sash(0.01, 0.0), sash(-.01, 0.0)
    f = sash if normal(sash, np.array(0.0), np.array(0.0)).dot(NS(4.0)) > 0 else (lambda x, y: sash(-np.asarray(x), y))
    wd = .038
    rel(c, f, [(-wd, -L / 2), (wd, -L / 2), (wd, L / 2), (-wd, L / 2)], .003, "fabric", bv=.001, trim=.006, trimmat="mesh", triml=.0008, back=.003, two=True, grit=0, step=.010)
    y0 = L * .5 - L * (3.75 / 8)
    emb(c, f, 0, y0 + .012, orbit(.026), .003, .0014, "mesh", 0, .008)
    # field link: a T of machined valves with two cables, on the left of the chest
    f = C.map(24, 1.315)
    m = on(f, 0, 0, .012, 38)
    q = Side(c, 1)
    q.add(cyl(.0155, .070, .002, 28), m @ T(0, 0, .014) @ AX["x"], "steel")
    for x, r_ in ((-.036, .019), (-.022, .0175), (.022, .0175), (.036, .019)):
        q.add(cyl(r_, .008, .0015, 28), m @ T(x, 0, .014) @ AX["x"], "gun")
    q.add(cyl(.0125, .020, .002, 24), m @ T(-.047, 0, .014) @ AX["x"], "chrome")
    q.add(box((.034, .040, .026), .004, 2), m @ T(0, .006, .014), "gun")
    q.add(cyl(.011, .040, .002, 24), m @ T(.006, .040, .014) @ AX["y"], "steel")
    q.add(box((.016, .003, .008), .001, 1), m @ T(0, .008, .028), "brass")
    p = lambda a, z_, o: tuple(C.at(a, z_, o))
    for j, mt in ((0, "cable"), (1, "shell")):
        hose(q, [p(30 + 3 * j, 1.352, .030), p(33 + 3 * j, 1.385, .036), p(36 + 4 * j, 1.42, .032), p(44 + 4 * j, 1.452, .034)], .0062, mt, 0)
    hose(q, [p(20, 1.296, .026), p(17, 1.262, .034), p(20, 1.225, .030), p(28, 1.205, .014)], .0075, "cable", .010, "chrome")
    slab(c, on(C.map(-9, 1.205), 0, 0, .009), chamfer([(-.020, -.012), (.020, -.012), (.020, .012), (-.020, .012)], .003), .004, "gun", back=.002)


def belt(M, cat):
    k = 1.24 if cat else 1.0
    W = Shell(shape([(.86, .012, 0, .150, .176, 2.5), (.95, .014, 0, .146, .172, 2.5), (1.03, .022, 0, .136, .163, 2.5)], s=(k, k * .97)))
    p = M.part("Belt", (0, 0, .98), bone="pelvis")
    p.info["shell"] = W
    W.tube(p, .84, 1.035, "rubber", -.010, 48, ribs=4, amp=.006)
    kk = W.map(0, .985).k
    L = math.pi * kk * .99
    f = W.map(0, .985)
    sheet(p, lambda u, v: W.at(360 * u, .962 + .046 * v, .004), 60, 3, .004, "polymer", closed=True, edge=.004, edgemat="polymer", lift=.001, bead=0)
    for i in range(26):
        p.add(ball(.0036, 8, .6), on(f, -L + 2 * L * i / 26, 0, .005), "steel")
    if not cat:  # red wrap over the belt's top edge
        sheet(p, lambda u, v: W.at(360 * u, 1.004 + .034 * v, .010 + .006 * math.sin(v * 9 + u * 40) * math.sin(math.pi * v)), 60, 8, .004, "fabric", closed=True, edge=0, bead=0, edgemat="fabric")
    # buckle
    m = on(f, 0, 0, .007)
    slab(p, m, chamfer([(-.046, -.034), (.046, -.034), (.046, .034), (-.046, .034)], .010), .009, "brass" if not cat else "armour", bv=.003, trim=.005, triml=.002, rivets=[(x, y) for x in (-.036, .036) for y in (-.024, .024)], rr=.003)
    emb(p, f, 0, 0, sun(.030), .016, .005)
    p.add(ball(.011, 16, .7), m @ T(0, 0, .013), "brass")
    # groin plate
    fg = W.map(0, .905, .046 if not cat else .052)
    rel(p, bow(fg, lambda x, y: .012 * np.exp(-(x / .03) ** 2)), chamfer([(-.066 * k, .052), (-.060 * k, -.010), (-.036 * k, -.062), (.036 * k, -.062), (.060 * k, -.010), (.066 * k, .052), (.03, .044), (-.03, .044)], .008), .010, "armour", bv=.004,
        rivets=[(-.05 * k, .036), (.05 * k, .036), (-.03 * k, -.05), (.03 * k, -.05)], back=.012, grooves=[[(-.05 * k, .02), (-.02, 0), (.02, 0), (.05 * k, .02)]])
    # hip plates
    for s, sd in ((1, "l"), (-1, "r")):
        q = Side(M.part("Hip" + sd.upper(), (0, .15 * s, .95), bone="pelvis", bone2="thigh_" + sd, share=.45), s)
        Wh = Shell(shape([(.72, .015, 0, .160, .215, 2.5), (.86, .012, 0, .152, .190, 2.5), (.98, .014, 0, .146, .176, 2.5)], s=(k, k)))
        if cat:
            fh = Wh.map(62, .870, .050)
            rel(q, fh, chamfer([(-.080, .085), (-.088, -.040), (-.050, -.098), (.062, -.110), (.088, -.030), (.080, .085)], .014), .011, "armour", bv=.004, trim=.011, triml=.004, rivets=.06, rin=.0055, rr=.0036, back=.010, two=True,
                fields=[(aff.rotate(rect(-.005, -.022, .005, .022), -25, origin=(0, 0)).buffer(0).__class__(aff.translate(aff.rotate(rect(-.005, -.022, .005, .022), -25), -.022 + .020 * i, -.02).exterior), -.006, "gun") for i in range(3)])
            rel(q, Wh.map(118, .87, .048), chamfer([(-.066, .080), (-.070, -.080), (.060, -.080), (.066, .080)], .014), .010, "armour", bv=.004, rivets=.07, back=.010, two=True)
        # pouches
        for a in ((86, 112) if not cat else (30, 96)):
            pouch(q, on(W.map(a, .965), 0, 0, .008), .062 if not cat else .058, .088, .040)
        if not cat:
            pouch(q, on(W.map(134, .960), 0, 0, .008), .055, .070, .036)
    # gun belt sling across to the left hip
    if not cat:
        ps = [(tuple(W.at(a, z_, .018))) for a, z_ in ((-88, .945), (-55, .925), (-20, .955), (0, .968))]
        strap(p, ps, [tuple(np.array(W.at(a, .95, .05)) - np.array(W.at(a, .95, 0))) for a in (-88, -55, -20, 0)], .024, .004)


def limb(P, Q, front):
    """Frame at P with z up to Q."""
    return frame3(P, Q - P, front)


def arms(M, B, Sh, El, Wr, cat):
    k = 1.42 if cat else 1.0
    m = limb(El, Sh, (1, 0, 0))
    LU = np.linalg.norm(Sh - El)
    U = Shell(shape([(-.02, 0, 0, .054, .054, 2.2), (.05, .002, 0, .060, .060, 2.3), (.14, .004, .002, .066, .066, 2.3), (.27, .004, 0, .068, .066, 2.2)], s=(k, k)), m)
    a = M.part("UpperArmL", tuple(Sh), bone="upperarm_l")
    U.tube(a, -.005, .25, "rubber", -.002, 40, ribs=12, amp=.005)
    rel(a, U.map(92, .115), chamfer([(-.090 * k, .062), (-.096 * k, -.022), (-.050 * k, -.060), (.055 * k, -.060), (.096 * k, -.018), (.090 * k, .062)], .012), .008, "armour" if cat else "frame", bv=.0035, rivets=.05, back=.010,
        grooves=[[(-.03 * k, .062), (-.03 * k, .01), (.03 * k, .01), (.03 * k, .062)]], two=True)
    rel(a, U.map(272, .10, .001), chamfer([(-.055 * k, .040), (-.05 * k, -.045), (.05 * k, -.045), (.055 * k, .040)], .010), .006, "armour" if cat else "frame", rivets=.06, back=.008)
    strap(a, [tuple(U.at(t, .166, .010)) for t in range(0, 361, 45)], [tuple(np.array(U.at(t, .166, .05)) - np.array(U.at(t, .166, 0))) for t in range(0, 361, 45)], .020)
    M.like("UpperArmR", "UpperArmL", MIRROR, (Sh[0], -Sh[1], Sh[2]), bone="upperarm_r")
    # elbow
    mf = limb(Wr, El, (1, 0, 0))
    F = Shell(shape([(-.01, 0, 0, .047, .044, 2.4), (.05, 0, 0, .054, .051, 2.6), (.13, .002, .002, .066, .062, 2.7), (.21, .002, .002, .072, .066, 2.6), (.27, 0, 0, .062, .058, 2.4)], s=(k * .96, k * .96)), mf)
    LF = np.linalg.norm(El - Wr)
    e = M.part("ElbowL", tuple(El), bone="lowerarm_l", bone2="upperarm_l", share=.35)
    ax = np.cross(Sh - El, Wr - El)
    ax /= np.linalg.norm(ax)
    ez = Vector(ax)
    em = ez.to_track_quat("Z", "Y").to_matrix().to_4x4()
    for s in (-1, 1):
        hub(e, T(*(El + ax * s * .040 * k)) @ (em if s > 0 else em @ R("x", 180)), .036 * k, .018)
    e.add(cyl(.047 * k, .080 * k, .004, 36), T(*El) @ em, "rubber")
    bis = (El - Sh) / LU + (El - Wr) / LF
    bis /= np.linalg.norm(bis)
    cup = ell(El + bis * .004, (.074 * k,) * 3, bis, (Sh - El) / LU + .001)
    rel(e, cup, chamfer([(-.052 * k, .040 * k), (-.058 * k, -.020 * k), (-.030 * k, -.074 * k), (.030 * k, -.074 * k), (.058 * k, -.020 * k), (.052 * k, .040 * k), (0, .064 * k)], .010), .008, "armour", bv=.0035, rivets=[(0, .035 * k), (0, -.045 * k)], back=.010, two=True)
    M.like("ElbowR", "ElbowL", MIRROR, (El[0], -El[1], El[2]), bone="lowerarm_r", bone2="upperarm_r", share=.35)
    # vambrace
    for s, sd in ((1, "l"), (-1, "r")):
        v = Side(M.part("Vambrace" + sd.upper(), (Wr[0], Wr[1] * s, Wr[2]), bone="lowerarm_" + sd), s)
        F.tube(v, -.015, LF - .01, "rubber", -.004, 40, ribs=14, amp=.004)
        per = math.pi * F.map(90, .12).k
        f = F.map(90, .125)
        rel(v, f, chamfer([(-per * .55, .085), (-per * .55, -.082), (-per * .30, -.104), (per * .30, -.104), (per * .55, -.082), (per * .55, .085), (per * .2, .110), (-per * .2, .110)], .010), .009, "armour", bv=.0038, back=.010, two=True, rivets=.075,
            grooves=[[(-per * .55, .035), (-per * .33, .02), (-per * .33, -.104)], [(per * .55, .035), (per * .33, .02), (per * .33, -.104)]])
        red = "shell" if not cat else "armour"
        rel(v, F.map(90, .125, .009), chamfer([(-.034 * k, .080), (-.030 * k, -.075), (.030 * k, -.075), (.034 * k, .080)], .010), .007, red, bv=.003, back=.004, rivets=[(x, y) for x in (-.022 * k, .022 * k) for y in (-.064, .068)])
        lit(v, on(F.map(90, .125, .016), 0, .012, .002, 90), .046 * k, .026 * k)
        v.add(box((.030, .012, .006), .002, 2), on(F.map(90, .125, .016), 0, -.040, .003), "brass")
        rel(v, F.map(270, .12), chamfer([(-per * .40, .080), (-per * .40, -.075), (per * .40, -.075), (per * .40, .080)], .012), .007, "armour", back=.010, rivets=.09)
        if cat:
            f = F.map(90, .012)
            rel(v, f, [(-per * .98, -.014), (per * .98, -.014), (per * .98, .014), (-per * .98, .014)], .011, "brass", bv=.004, rivets=[(x, 0) for x in np.linspace(-per * .85, per * .85, 9)], rmat="brass", back=.012, two=True)
        else:
            v.add(lathe([(.0525, 0), (.056, .004), (.056, .014), (.0525, .018)], 40), Matrix(F.m) @ T(0, 0, -.004), "gun")
    # hands: plates on the back and on every finger bone
    b = lambda n: np.array(B.bone(n))
    Mi, Ix, Pi = b("middle_01_l"), b("index_01_l"), b("pinky_01_l")
    d = (Mi - Wr) / np.linalg.norm(Mi - Wr)
    ac = Ix - Pi
    ac -= d * ac.dot(d)
    ac /= np.linalg.norm(ac)
    nb = np.cross(ac, d)  # back of the hand
    if nb.dot(np.array([0, 0, 1.0]) + np.array([.3, .5, 0])) < 0:
        nb = -nb
    h = M.part("HandL", tuple(Wr), bone="hand_l")
    LH = np.linalg.norm(Mi - Wr)
    kk = 1.20 if cat else 1.0
    def hm(p, z_, y_):
        x_ = np.cross(y_, z_)
        return Matrix(((x_[0], y_[0], z_[0], p[0]), (x_[1], y_[1], z_[1], p[1]), (x_[2], y_[2], z_[2], p[2]), (0, 0, 0, 1)))
    o = Wr + d * LH * .50 + nb * (.019 if not cat else .024) + ac * -.004
    pl = bow(plane(hm(o, nb, d)), lambda x, y: -.9 * x ** 2 * 9 - 3.0 * y ** 2)
    rel(h, pl, chamfer([(-.036 * kk, -.042), (.036 * kk, -.042), (.044 * kk, .012), (.040 * kk, .040), (-.040 * kk, .034), (-.044 * kk, .008)], .009), .008, "armour", bv=.003, back=.012, rivets=[(-.026 * kk, -.030), (.026 * kk, -.030), (.028 * kk, .024), (-.028 * kk, .020)],
        grooves=[[(-.044 * kk, .008), (0, -.004), (.044 * kk, .012)]])
    M.like("HandR", "HandL", MIRROR, (Wr[0], -Wr[1], Wr[2]), bone="hand_r")
    for fn in ("index", "middle", "ring", "pinky", "thumb"):
        for i in (1, 2, 3):
            n = f"{fn}_0{i}_l"
            p0 = b(n)
            p1 = b(f"{fn}_0{i + 1}_l") if i < 3 else np.array(B.tails[B.bones.index(n)]) + 0
            v = p1 - p0
            Lb = np.linalg.norm(v)
            v /= Lb
            nn = nb - v * nb.dot(v)
            nn /= np.linalg.norm(nn)
            if fn == "thumb":
                nn = nn * .45 + ac * .9
                nn -= v * nn.dot(v)
                nn /= np.linalg.norm(nn)
            wd = {"index": .0200, "middle": .0205, "ring": .0195, "pinky": .0175, "thumb": .0230}[fn] * (1 - .06 * (i - 1)) * (1.28 if cat else 1.06)
            pt = M.part(f"Fing{fn}{i}L", tuple(p0), bone=n)
            mm = hm(p0 + v * Lb * .5 + nn * (.0045 if not cat else .006), nn, v)
            pt.add(box((wd, Lb * .84, wd * .72), wd * .22, 3), mm, "armour" if cat and i < 3 else "gun")
            pt.add(box((wd * .70, Lb * .46, .003), .001, 1), mm @ T(0, 0, wd * .37), "steel")
            pt.add(cyl(wd * .40, wd * .98, .0015, 18), hm(p0, nn, v) @ AX["x"], "gun")
            M.like(f"Fing{fn}{i}R", f"Fing{fn}{i}L", MIRROR, (p0[0], -p0[1], p0[2]), bone=n[:-1] + "r")


def legs(M, Hi, Kn, An, cat):
    k = 1.28 if cat else 1.0
    LT, LC = np.linalg.norm(Hi - Kn), np.linalg.norm(Kn - An)
    m = limb(Kn, Hi, (1, 0, 0))
    H = Shell(shape([(0, .000, .006, .076, .074, 2.3), (.10, .012, .002, .090, .080, 2.4), (.22, .024, -.006, .104, .090, 2.4), (.33, .026, -.012, .112, .094, 2.4), (.43, .024, -.016, .112, .090, 2.3)], s=(k * .98, k)), m)
    t = M.part("ThighL", tuple(Hi), bone="thigh_l")
    H.tube(t, .02, .40, "carbon" if not cat else "rubber", -.006, 44, ribs=10, amp=.005)
    f = H.map(22, .215)
    rel(t, f, chamfer([(-.090 * k, .120), (-.100 * k, .000), (-.075 * k, -.130), (.090 * k, -.130), (.122 * k, -.020), (.112 * k, .135), (.02, .150)], .014), .009 if not cat else .012, "frame" if not cat else "armour", bv=.0040, back=.012, two=True, rivets=.085, rin=.012,
        grooves=[[(-.05 * k, -.13), (-.045 * k, -.03), (.055 * k, -.01), (.06 * k, .13)]],
        fields=[(aff.translate(aff.rotate(rect(-.0045, -.020, .0045, .020), -25), .082 * k - .018 * i, -.072), -.006, "gun") for i in range(3)] if cat else [(chamfer([(-.03, .02), (.035, .035), (.035, .10), (-.03, .09)], .008), .003, None)])
    rel(t, H.map(150, .20), chamfer([(-.085 * k, .11), (-.09 * k, -.11), (.085 * k, -.11), (.08 * k, .09)], .014), .008, "frame" if not cat else "armour", back=.012, rivets=.09, two=True)
    if not cat:
        for z_ in (.120, .165):
            A = list(range(-30, 331, 40))
            strap(t, [tuple(H.at(a, z_, .012)) for a in A], [tuple(np.array(H.at(a, z_, .05)) - np.array(H.at(a, z_, 0))) for a in A], .026)
        buckle(t, on(H.map(16, .165), 0, 0, .017), .036, .032)
    M.like("ThighR", "ThighL", MIRROR, (Hi[0], -Hi[1], Hi[2]), bone="thigh_r")
    if not cat:  # magazine case on the right thigh
        q = Side(M.parts["Belt"], -1)
        x = M.part("ThighCase", (Hi[0], -Hi[1], Hi[2]), bone="thigh_r")
        pouch(Side(x, -1), on(H.map(92, .20), 0, 0, .016), .075, .170, .050)
        Side(x, -1).add(box((.050, .060, .030), .006, 2), on(H.map(92, .20), 0, .100, .040), "gun")
    # knee
    n = M.part("KneeL", tuple(Kn), bone="calf_l", bone2="thigh_l", share=.5)
    for s in (-1, 1):
        hub(n, T(Kn[0] - .010, Kn[1] + s * .078 * k, Kn[2]) @ AX["y" if s > 0 else "-y"], .036 * k, .016)
    n.add(cyl(.066 * k, .150 * k, .006, 40), T(Kn[0] - .008, Kn[1], Kn[2]) @ AX["y"], "rubber")
    if cat:
        e = ell((Kn[0] - .002, Kn[1], Kn[2] + .012), (.142, .118, .128), (1, 0, .05), (0, 0, 1))
        rel(n, e, Point(0, 0).buffer(.128, 10), .012, "armour", bv=.005, back=.014, two=True)
        emb(n, e, 0, .005, sun(.050), .012, .0016, "brass")
        e2 = ell((Kn[0] + .004, Kn[1], Kn[2] + .014), (.172, .140, .158), (1, 0, .05), (0, 0, 1))
        P = [(.150 * math.cos(math.radians(a)), .150 * math.sin(math.radians(a))) for a in np.linspace(12, 168, 21)] + [(.112 * math.cos(math.radians(a)), .112 * math.sin(math.radians(a))) for a in np.linspace(168, 12, 21)]
        rel(n, e2, P, .014, "brass", bv=.004, rivets=.045, rin=.012, back=.020, two=True, rr=.0045)
    else:
        e = bow(ell((Kn[0] - .010, Kn[1], Kn[2] + .012), (.108, .092, .110), (1, 0, .05), (0, 0, 1)), lambda x, y: .010 * np.exp(-(x / .022) ** 2) * (1 + y * 5))
        rel(n, e, chamfer([(-.056, .086), (-.086, .030), (-.076, -.060), (-.040, -.086), (.040, -.086), (.076, -.060), (.086, .030), (.056, .086)], .012), .010, "armour", bv=.0045, rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.048, .070), (.066, -.046), (.034, -.072))], back=.014, two=True,
            grooves=[[(-.086, .03), (-.05, .012), (.05, .012), (.086, .03)], [(-.034, .086), (-.03, .060), (.03, .060), (.034, .086)]], fields=[(LineString([(-.056, .086), (.056, .086)]).buffer(.006), .0006, "shell", .0005)])
    M.like("KneeR", "KneeL", MIRROR, (Kn[0], -Kn[1], Kn[2]), bone="calf_r", bone2="thigh_r", share=.5)
    # greave
    mc = limb(An, Kn, (1, 0, 0))
    if cat:
        rows = [(-.03, -.010, .002, .140, .122, 2.5), (.05, -.012, .002, .130, .113, 2.5), (.16, -.018, .004, .114, .100, 2.5), (.28, -.022, .006, .118, .106, 2.5), (.40, -.018, .004, .122, .108, 2.4)]
    else:
        rows = [(.00, -.012, .004, .070, .062, 2.5), (.08, -.014, .005, .073, .065, 2.6), (.20, -.022, .007, .084, .076, 2.6), (.31, -.024, .008, .094, .084, 2.6), (.42, -.018, .006, .090, .082, 2.4)]
    G = Shell(rows, mc)
    g = M.part("GreaveL", tuple(Kn), bone="calf_l")
    G.tube(g, .0, .41, "rubber", -.006, 44, ribs=9, amp=.004)
    f = G.map(0, .20)
    G_AT[0] = tuple(f(np.array(0.0), np.array(0.0)))
    kk = f.k
    key = bow(f, lambda x, y: (.012 if not cat else .006) * np.exp(-(x / .020) ** 2))
    h = math.pi / 2 * kk
    if cat:
        P = [(-h * 1.10, .150), (-h * 1.12, -.205), (-h * .55, -.232), (0, -.215), (h * .55, -.232), (h * 1.12, -.205), (h * 1.10, .150), (h * .6, .178), (0, .150), (-h * .6, .178)]
    else:
        P = [(-h * .98, .150), (-h * 1.02, .02), (-h * .92, -.170), (-h * .5, -.196), (h * .5, -.196), (h * .92, -.170), (h * 1.02, .02), (h * .98, .150), (h * .55, .188), (.03, .150), (-.03, .150), (-h * .55, .188)]
    rel(g, key, chamfer(P, .010), .010 if not cat else .013, "armour", bv=.0045, back=.014, two=True, gw=.0028, gd=.0024, rivets=[(s * h * x, y) for s in (-1, 1) for x, y in ((.86, .125), (.90, .0), (.80, -.155))],
        grooves=[[(-h * .62, .17), (-h * .55, .0), (-h * .62, -.21)], [(h * .62, .17), (h * .55, .0), (h * .62, -.21)], [(-h * .55, .0), (-h * .30, -.03), (h * .30, -.03), (h * .55, .0)]] if not cat else [[(-h * .8, .16), (-h * .74, -.215)], [(h * .8, .16), (h * .74, -.215)]])
    # plates on the shin's flanks, a hatch, vents
    for s in (-1, 1):
        kf = G.map(s * 58, .20, .010 if not cat else .013)
        yy = ((-.140, .090) if not cat else (-.120, .095))
        ww = .030 if not cat else .042
        rel(g, kf, chamfer([(-ww, yy[0]), (ww, yy[0] - s * .014), (ww * 1.1, yy[1] - .02), (ww * .4, yy[1] + .01), (-ww, yy[1])], .008), .005, "armour", bv=.0025, back=.004, rivets=[(-ww * .7, yy[0] + .012), (ww * .7, yy[0] + .012), (-ww * .6, yy[1] - .014)], rr=.0036,
            grooves=[[(-ww, yy[0] + .075), (0, yy[0] + .085), (ww * 1.05, yy[0] + .070)]], fields=[(rect(-ww * .6, yy[0] + .030 + .012 * i, ww * .6, yy[0] + .036 + .012 * i), -.0035, "gun") for i in range(3)])
    # gold at the top
    if not cat:
        P = [(-.072, .178), (-.078, .140), (-.036, .112), (-.022, .092), (.022, .092), (.036, .112), (.078, .140), (.072, .178), (.030, .146), (-.030, .146)]
        rel(g, bow(key, lambda x, y: .010), chamfer(P, .005), .006, "brass", bv=.0025, rivets=[(-.058, .152), (.058, .152), (0, .112)], rr=.004, back=.006)
        rel(g, G.map(180, .20), chamfer([(-h * .85, .175), (-h * .9, -.16), (h * .9, -.16), (h * .85, .175)], .016), .009, "frame", back=.012, rivets=.09, two=True, grooves=[[(0, .175), (0, -.16)]])
        for z_ in (.055,):
            A = list(range(100, 261, 32))
            strap(g, [tuple(G.at(a, z_, .012)) for a in A], [tuple(np.array(G.at(a, z_, .05)) - np.array(G.at(a, z_, 0))) for a in A], .022)
        # the leg's power line on the outside
        q = [tuple(G.at(100, z_, o)) for z_, o in ((.375, .018), (.335, .030), (.30, .026))]
        hose(g, q, .0065, "cable", 0, "chrome")
        g.add(lathe([(.012, -.045), (.017, -.040), (.017, .040), (.012, .045)], 24), T(*G.at(100, .245, .024)) @ Matrix(limb(np.zeros(3), Kn - An, (1, 0, 0))), "frame")
        for z_ in (.205, .285):
            g.add(lathe([(.013, -.006), (.019, -.004), (.019, .004), (.013, .006)], 24), T(*G.at(100, z_, .024)) @ Matrix(limb(np.zeros(3), Kn - An, (1, 0, 0))), "brass")
        hose(g, [tuple(G.at(100, z_, o)) for z_, o in ((.19, .026), (.15, .030), (.11, .024), (.07, .014))], .0065, "cable", 0, "chrome")
    else:
        for y0, up in ((.150, 1), (-.196, -1)):  # toothed gold bands at the knee and the ankle
            xs = np.linspace(-h * 1.10, h * 1.10, 5)
            top_ = [(x, y0 + up * (.030 if up > 0 else .010) * (1 if abs(x) > .02 else .2)) for x in np.linspace(-h * 1.10, h * 1.10, 9)]
            low_ = []
            for i in range(28, -1, -1):
                x = -h * 1.10 + 2.2 * h * i / 28
                tooth = .020 if i % 7 == 0 and 0 < i < 28 else 0
                low_.append((x, y0 - up * (.018 + tooth)))
            rel(g, bow(key, lambda x, y: .010), Polygon(top_ + low_).buffer(0), .008, "brass", bv=.0028, rivets=[(x, y0) for x in np.linspace(-h, h, 9)], rr=.0042, rmat="brass", back=.010)
        rel(g, G.map(180, .20), chamfer([(-h * .85, .16), (-h * .9, -.205), (h * .9, -.205), (h * .85, .16)], .018), .012, "armour", back=.014, rivets=.10, two=True, fields=[(rect(-.045, .02 + .022 * i, .045, .032 + .022 * i), -.007, "gun") for i in range(4)])
    M.like("GreaveR", "GreaveL", MIRROR, (Kn[0], -Kn[1], Kn[2]), bone="calf_r")
    boots(M, An, cat)


def boots(M, An, cat):
    b = M.part("BootL", tuple(An), bone="foot_l")
    y0 = .197
    lo = -.055 if cat else -.022
    k = 1.30 if cat else 1.0
    def plan(g):  # the sole seen from above: x along the foot, y out
        return [(-.105 * k - g, -.036 * k - g * .6), (-.085 * k, -.046 * k - g), (.02, -.043 * k - g), (.12, -.052 * k - g), (.215, -.047 * k - g), (.270 * (1.06 if cat else 1) + g, -.022 * k), (.272 * (1.06 if cat else 1) + g, .020 * k), (.205, .052 * k + g), (.11, .057 * k + g),
                (.01, .046 * k + g), (-.085 * k, .046 * k + g), (-.105 * k - g, .036 * k + g * .6)]
    top = lambda z_: Matrix(((1, 0, 0, 0), (0, 1, 0, y0), (0, 0, 1, z_), (0, 0, 0, 1)))
    s0 = Polygon(plan(.010)).buffer(-.006).buffer(.006)
    rel(b, plane(top(lo + .012)), s0, .030 if not cat else .052, "gun" if cat else "rubber", bv=.004, back=.004, grit=.4, wall="gun" if cat else "rubber")
    s1 = s0.buffer(.004)
    for i in range(11):  # lugs
        x = -.115 * k + (.40 * (1.06 if cat else 1)) * i / 10.5
        g = rect(x, -.2, x + .022, .2).intersection(s1)
        if i in (4,):
            continue
        for q in polys(g):
            rel(b, plane(top(lo)), q, .020 if not cat else .034, "rubber" if not cat else "gun", bv=.003, back=0, grit=0)
    zt = lo + (.042 if not cat else .064)
    # the shoe: stacked rounded outlines
    F = [(zt - .004, .275 * (1.05 if cat else 1), -.108 * k, .056 * k), (zt + .022, .268 * (1.05 if cat else 1), -.106 * k, .055 * k), (zt + .045, .225, -.100 * k, .052 * k), (zt + .066, .150, -.092 * k, .048 * k), (zt + .095, .085, -.085 * k, .046 * k), (zt + .125, .070 * k, -.080 * k, .046 * k)]
    S_ = Shell([(z_, (a + c) / 2, y0, (a - c) / 2, w_, 3.2) for z_, a, c, w_ in F], smooth=.6)
    sheet(b, lambda u, v: S_.at(360 * u, lerp(F[0][0], F[-1][0], v)), 56, 16, .004, "polymer" if not cat else "armour", closed=True, edge=0, bead=0, edgemat="polymer")
    # toe cap
    if cat:
        e = ell((.165, y0, zt - .012), (.142, .086, .090), (.72, 0, .69), (-.69, 0, .72))
        rel(b, e, chamfer([(-.080, -.060), (-.094, .010), (-.076, .070), (.076, .070), (.094, .010), (.080, -.060)], .02), .010, "armour", bv=.0045, back=.020, two=True, rivets=[(-.06, .052), (.06, .052)], grooves=[[(-.03, -.06), (-.03, .07)], [(.03, -.06), (.03, .07)]])
    else:
        e = ell((.185, y0, zt - .016), (.098, .062, .068), (.70, 0, .71), (-.71, 0, .70))
        rel(b, e, Polygon(chamfer([(-.066, -.048), (-.070, .010), (-.050, .050), (.050, .050), (.070, .010), (.066, -.048)], .02)), .005, "polymer", bv=.0025, back=.012, two=True, rivets=[(x, .040) for x in (-.035, 0, .035)], rr=.003)
        for z_ in range(4):
            b.add(taper([(.085 + .020 * z_, y0 - .030, zt + .090 - .016 * z_), (.095 + .020 * z_, y0, zt + .098 - .016 * z_), (.085 + .020 * z_, y0 + .030, zt + .090 - .016 * z_)], .0035, .0035, 6), None, "carbon")
    # instep plates
    n = 4 if cat else 3
    for i in range(n):
        x, z_ = (.135 - .042 * i, zt + .068 + .028 * i) if cat else (.150 - .038 * i, zt + .062 + .030 * i)
        e = ell((x - .050 * k, y0, z_ - .062 * k), (.112 * k, .080 * k, .108 * k), (.62, 0, .78), (-.78, 0, .62))
        rel(b, e, chamfer([(-.084 * k, -.030), (-.074 * k, .030), (.074 * k, .030), (.084 * k, -.030), (.03, -.038), (-.03, -.038)], .009), .007 + .001 * i, "armour", bv=.0035, back=.012, two=True, rivets=[(-.062 * k, 0), (.062 * k, 0)])
    # heel guard and ankle discs
    rel(b, S_.map(180, zt + .055), chamfer([(-.080 * k, -.040), (-.070 * k, .048), (.070 * k, .048), (.080 * k, -.040)], .012), .008, "armour" if cat else "frame", back=.008, rivets=.06)
    for s in (-1, 1):
        hub(b, T(An[0] - .012, An[1] + s * (.078 if cat else .056), An[2] + .022 + (.012 if cat else 0)) @ AX["y" if s > 0 else "-y"], .040 if cat else .030, .016)
    M.like("BootR", "BootL", MIRROR, (An[0], -An[1], An[2]), bone="foot_r")


def helmet(M, cat):
    h = M.part("Helmet", (.045, 0, 1.64), bone="head")
    cx, cz = .042, 1.660
    R0 = (.128, .100, .122)
    up = ell((cx, 0, cz), R0, (0, 0, 1), (1, 0, 0))   # from the crown: y forward, x to the wearer's right
    k = up.k
    q = math.pi / 2 * k
    ring_ = lambda r, a0, a1, n=30: [(r * math.sin(math.radians(a)), r * math.cos(math.radians(a))) for a in np.linspace(a0, a1, n)]
    dome = Polygon(ring_(q * .84, -62, 62, 20) + ring_(q * 1.18, 68, 292, 44))
    seams = [[(s * .026, .14), (s * .030, 0), (s * .026, -.19)] for s in (-1, 1)] + [[(s * .19, -.010), (s * .030, .004)] for s in (-1, 1)] + [[(s * .15, -.115), (s * .030, -.080)] for s in (-1, 1)]
    rel(h, up, dome, .007, "armour", bv=.004, grooves=seams, gw=.0026, gd=.0022, back=.012, two=True, step=.010, rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.045, .10), (.10, .03), (.12, -.05), (.06, -.13))], rr=.0036)
    J = Shell([(-.125, .046, 0, .076, .062, 2.3), (-.080, .052, 0, .098, .077, 2.3), (-.030, .050, 0, .116, .092, 2.3), (.030, .042, 0, .122, .096, 2.2), (.060, .042, 0, .120, .094, 2.2)], np.array(T(0, 0, cz)))
    J.tube(h, -.120, .058, "gun", -.008, 52, 6)
    for s in (-1, 1):
        d = Side(h, s)
        # cheek and back of the neck
        rel(d, J.map(74, -.045), chamfer([(-.052, .060), (-.060, -.030), (-.020, -.072), (.056, -.060), (.066, .062)], .010), .008, "armour", bv=.0035, back=.010, rivets=[(.050, -.045), (.052, .040)], grooves=[[(-.052, .012), (.01, .004), (.02, -.072)]])
        rel(d, J.map(136, -.030), chamfer([(-.052, .070), (-.050, -.058), (.074, -.068), (.074, .070)], .008), .008, "armour", bv=.0035, back=.010, rivets=[(.02, -.05), (-.035, -.045)], fields=[(rect(-.026, -.030 + .015 * i, .030, -.022 + .015 * i), -.005, "gun") for i in range(3)])
        em = T(cx - .010, .099, cz - .016) @ AX["y"]
        hub(d, em, .034, .018, "steel", "gun")
    front = lambda x, z_, y=0.0, yaw=0, pitch=0, roll=0: fr(x, y, cz + z_, yaw, pitch, roll)
    if cat:
        # brow: a low heavy ridge, eyes cut under it
        rel(h, J.map(0, .032, .004), chamfer([(-.125, -.010), (-.100, .034), (-.020, .050), (.020, .050), (.100, .034), (.125, -.010), (.060, -.006), (.012, -.022), (-.012, -.022), (-.060, -.006)], .006), .009, "armour", bv=.0040, back=.012, rivets=[(-.09, .014), (.09, .014)], rr=.004)
        rel(h, J.map(0, .002, -.002), [(-.108, -.026), (.108, -.026), (.108, .022), (-.108, .022)], .004, "glass", bv=.001, grit=0)
        eye = [(.016, -.010), (.062, -.004), (.070, .006), (.020, -.001)]
        rel(h, J.map(0, .006, .0025), eye, .003, "glow", bv=.0008, grit=0)
        if KIND in ("Blade", "Breacher"):
            rel(h, J.map(0, .006, .0025), [(-x, y) for x, y in eye[::-1]], .003, "glow", bv=.0008, grit=0)
        # a ridge over the skull, ending in a lamp housing
        rel(h, up, [(-.017, .128), (.017, .128), (.020, -.02), (.015, -.17), (-.015, -.17), (-.020, -.02)], .013, "shell" if KIND in ("Captain", "Breacher") else "armour", bv=.0045, back=.004, rivets=[(0, .09), (0, .0), (0, -.09)], fields=[(rect(-.009, .03, .009, .06), -.006, "gun")])
        if KIND in ("Captain", "Breacher"):  # a red stripe over the skull
            rel(h, up, [(-.036, .118), (.036, .118), (.040, -.02), (.032, -.165), (-.032, -.165), (-.040, -.02)], .0105, "shell", bv=.002, back=.004)
        if KIND in ("Blade", "Captain"):  # the star on the brow
            for q_ in orbit(.012, False):
                emb(h, J.map(0, .054, .004), 0, .0, [q_], .010, .003, step=.004)
        if KIND in ("", "Captain"):
            # lens cluster over the right eye
            m = front(.150, .012, -.048, -20)
            slab(h, m, chamfer([(-.030, -.022), (.026, -.022), (.030, .020), (-.024, .026)], .006), .014, "gun", bv=.003, back=.016, rivets=[(-.022, .018), (.02, -.015)])
            lens(h, m @ T(.004, .000, .014), .0125, "glow", "steel", .014)
            lens(h, m @ T(-.018, .012, .012), .0062, "glow", "steel", .010)
            lens(h, m @ T(-.018, -.010, .012), .0062, "glow", "steel", .010)
            if KIND:  # a fourth, larger eye
                lens(h, m @ T(.016, .020, .010), .0085, "glow", "steel", .016)
        elif KIND == "Rifle":  # one big aiming eye
            m = front(.146, .010, -.044, -18)
            slab(h, m, chamfer([(-.024, -.022), (.024, -.022), (.026, .018), (-.020, .024)], .006), .012, "gun", bv=.003, back=.016, rivets=[(-.018, .016), (.018, -.016)])
            lens(h, m @ T(.002, .000, .012), .0165, "glow", "steel", .020)
        if KIND == "":
            for s in (-1, 1):  # lamps at the temples
                mm = front(.075, .088, s * .088, 0)
                h.add(cyl(.0165, .050, .003, 26), mm @ T(0, 0, -.022), "gun")
                h.add(box((.012, .034, .024), .003, 2), T(.050, s * .084, cz + .070), "steel")
                lens(h, mm @ T(0, 0, .002), .0105, "glow", "steel", .008)
        else:  # sensor box at the right temple, aerials
            h.add(box((.044, .022, .034), .004, 2), T(.052, -.103, cz + .050), "gun")
            lens(h, front(.076, .052, -.104), .0085, "glow", "steel", .007)
            for s in {"Rifle": (-1,), "Captain": (-1, 1)}.get(KIND, ()):
                h.add(cyl(.0055, .040, .001, 14), T(.030, s * .108, cz + .056), "steel")
                h.add(taper([(.030, s * .108, cz + .050), (.024, s * .112, cz + .205)], .0026, .0016, 8), None, "gun")
                h.add(ball(.0034, 8), T(.024, s * .112, cz + .207), "steel")
        if KIND in ("Blade", "Breacher"):  # a closed face: a keel, slanted breathing cuts
            h.add(loft([(.095, .070, cz - .124, cz - .018, 4), (.140, .054, cz - .122, cz - .018, 3.2), (.176, .026, cz - .116, cz - .022, 2.4), (.194, .008, cz - .108, cz - .030, 2.0)], 32, 4, sub=3), None, "armour")
            slab(h, front(.192, -.026, pitch=40), chamfer([(-.014, -.020), (.014, -.020), (.022, .018), (-.022, .018)], .004), .006, "armour" if KIND == "Blade" else "shell", back=.008)
            for s in (-1, 1):
                ms = fr(.170, s * .032, cz - .074, s * 38)
                for i in range(4 if KIND == "Blade" else 3):
                    h.add(box((.0048, .046 - .006 * i, .010), .0012, 1), ms @ T(s * (-.012 + .0115 * i), .004 * i, .001) @ R("z", s * 16), "gun")
        else:
            # snout: a grilled wedge with cut cheeks
            h.add(loft([(.095, .066, cz - .122, cz - .022, 4), (.150, .046, cz - .116, cz - .022, 4), (.183, .029, cz - .108, cz - .028, 4), (.190, .025, cz - .104, cz - .034, 4)], 28, 4, sub=3), None, "armour")
            mm = front(.1885, -.070)
            for i in range(5):
                h.add(box((.0052, .050 - .006 * abs(i - 2), .012), .0015, 1), mm @ T((i - 2) * .0095, 0, .002), "gun")
            slab(h, front(.186, -.028, pitch=48), chamfer([(-.020, -.016), (.020, -.016), (.013, .018), (-.013, .018)], .004), .006, "armour", back=.008)
        for s in (-1, 1):
            d = Side(h, s)
            ms = fr(.165, .047, cz - .070, 52)
            for i in range(3 if KIND in ("", "Rifle", "Captain") else 0):
                d.add(box((.005, .030, .008), .0012, 1), ms @ T(-.012 + .011 * i, 0, -.003) @ R("z", -14), "gun")
            mc = fr(.120, .074, cz - .092, 42, -12)
            d.add(lathe([(0, -.020), (.022, -.020), (.0245, -.012), (.0245, .012), (.021, .018), (.017, .018), (.015, .012), (0, .012)], 28), mc, "steel")
            for i in range(3):
                d.add(box((.024, .003, .004), .0006, 1), mc @ T(0, -.007 + .007 * i, .013), "gun")
            hose(d, [(.112, .078, cz - .102), (.085, .100, cz - .112), (.040, .108, cz - .096), (.012, .102, cz - .062)], .0125, "rubber", .009)
        return
    # ---- the guard ----
    rel(h, J.map(0, .036, .005), chamfer([(-.150, -.036), (-.140, .032), (-.040, .042), (.040, .042), (.140, .032), (.150, -.036), (.105, -.012), (.045, -.006), (.012, -.020), (-.012, -.020), (-.045, -.006), (-.105, -.012)], .005), .010, "brass", bv=.0035, back=.012, trim=.006, triml=.002,
        rivets=[(s * x, .014) for s in (-1, 1) for x in (.06, .095, .128)], rr=.0036)
    m = front(.170, .062, pitch=14)
    slab(h, m, chamfer([(-.017, -.034), (.017, -.034), (.021, .012), (.013, .036), (-.013, .036), (-.021, .012)], .004), .010, "brass", bv=.0025, trim=.0035, triml=.0018, back=.014)
    emb(h, plane(m), 0, .010, orbit(.011, False), .010, .003)
    h.add(ball(.007, 14, .7), m @ T(0, -.018, .012), "brass")
    rel(h, up, [(-.016, .150), (.016, .150), (.014, .06), (-.014, .06)], .013, "brass", bv=.003, back=.004)
    # goggles
    rel(h, J.map(0, -.002, .000), chamfer([(-.120, -.026), (.120, -.026), (.120, .022), (-.120, .022)], .006), .010, "gun", bv=.003, back=.006, rivets=[(-.10, .010), (-.10, -.014), (.10, .010), (.10, -.014)], grit=.5)
    m = front(.158, -.003, -.034, -14)
    lens(h, m, .0195, "lamp", "steel", .016)
    for x, y in ((-.034, .012), (-.034, -.011)):
        lens(h, m @ T(x, y, -.010), .0062, "lamp", "steel", .010)
    f = J.map(0, -.002, .010)
    rel(h, f, chamfer([(.018, -.018), (.092, -.018), (.096, .014), (.020, .012)], .005), .004, "steel", bv=.0015, grit=0, fields=[(chamfer([(.024, -.013), (.086, -.013), (.089, .009), (.026, .007)], .004), -.002, "glass", .001)])
    for i in range(3):
        rel(h, f, [(.030, .002 - .006 * i), (.030 + .020 - .004 * i, .002 - .006 * i), (.050 - .004 * i, .0038 - .006 * i), (.030, .0038 - .006 * i)], .0032, "lamp", bv=.0004, grit=0)
    # mask: ivory cheeks to a ridge, a black grille down the middle, breather cans and hoses
    for s in (-1, 1):
        d = Side(h, s)
        rel(d, bow(J.map(26, -.072), lambda x, y: .042 * np.clip(1 - (x + .055) / .080, 0, 1)), chamfer([(-.040, .046), (-.034, -.046), (.020, -.040), (.052, .004), (.052, .046)], .006), .008, "armour", bv=.003, back=.024, rivets=[(.040, .030), (.012, -.028)], grooves=[[(-.036, .010), (.010, .0), (.052, .020)]])
        mc = fr(.122, .068, cz - .094, 36, -10)
        d.add(lathe([(0, -.024), (.024, -.024), (.027, -.016), (.027, .012), (.024, .018), (.019, .018), (.017, .010), (0, .010)], 30), mc, "steel")
        d.add(lathe([(.0275, -.006), (.0295, -.004), (.0295, .004), (.0275, .006)], 30), mc, "gun")
        for i in range(4):
            d.add(box((.030, .003, .004), .0006, 1), mc @ T(0, -.0105 + .007 * i, .0115), "gun")
        hose(d, [(.108, .080, cz - .104), (.078, .104, cz - .112), (.040, .112, cz - .092), (.018, .110, cz - .058), (.020, .104, cz - .035)], .0125, "rubber", .009)
    h.add(loft([(.110, .030, cz - .122, cz - .034, 4), (.188, .025, cz - .118, cz - .034, 4), (.214, .018, cz - .108, cz - .046, 4)], 24, 4, sub=2), None, "gun")
    mm = front(.216, -.075)
    for i in range(7):
        h.add(box((.034 - .001 * i, .0042, .012), .001, 1), mm @ T(0, .024 - .0085 * i, 0) @ R("x", 20), "steel")
    slab(h, front(.190, -.038, pitch=35), chamfer([(-.022, -.016), (.022, -.016), (.012, .022), (-.012, .022)], .005), .008, "armour", back=.012)
    # lamp on the left, sensor on the right, aerial
    d = Side(h, 1)
    mm = front(.085, .052, .122)
    d.add(cyl(.018, .046, .003, 28), mm @ T(0, 0, -.020), "gun")
    d.add(lathe([(.0182, -.010), (.0205, -.008), (.0205, .004), (.0182, .006)], 28), mm, "steel")
    lens(d, mm @ T(0, 0, .003), .0125, "lamp", "steel", .008)
    d.add(box((.030, .020, .018), .004, 2), T(.056, .106, cz + .046), "steel")
    d.add(taper([(.030, .104, cz + .040), (.026, .108, cz + .170)], .0024, .0016, 8), None, "gun")
    d.add(cyl(.005, .034, .001, 14), T(.030, .104, cz + .052), "steel")
    d.add(ball(.0032, 8), T(.026, .108, cz + .172), "steel")
    d = Side(h, -1)
    d.add(box((.048, .024, .032), .005, 2), T(.060, .110, cz + .044), "gun")
    d.add(box((.020, .004, .018), .001, 1), T(.066, .123, cz + .044), "glow")
    lens(d, front(.084, .044, .110), .0075, "glow", "steel", .006)
    d.add(box((.030, .016, .010), .002, 2), T(.052, .108, cz + .064), "brass")
    # ---- crest ----
    c = M.part("Crest", (.04, 0, cz + .14), bone="head")
    A0, A1 = 34, 205  # degrees round the skull, 0 = front, 90 = top
    ctr = np.array([cx, 0, cz])
    pos = lambda a, r_: ctr + np.array([math.cos(math.radians(a)) * (R0[0] + r_), 0, math.sin(math.radians(a)) * (R0[2] + r_)])
    def arch(r0, r1, a0, a1, w_, mat, bv=.003):
        P = [pos(a, r1) for a in np.linspace(a0, a1, 26)] + [pos(a, r0) for a in np.linspace(a1, a0, 26)]
        c.add(prism([(p[0], p[2]) for p in P], w_, bv, 2), None, mat)
    arch(.044, .062, 40, 176, .034, "brass")
    arch(.006, .016, 44, 172, .020, "brass")
    for a in np.linspace(50, 166, 12):
        p, q_ = pos(a, .010), pos(a, .048)
        c.add(taper([tuple(p), tuple(q_)], .0055, .0055, 8), None, "brass")
    arch(.002, .040, 66, 160, .010, "gun")
    p = pos(38, .054)
    c.add(box((.026, .046, .026), .004, 2), T(*p) @ R("y", -52), "brass")
    for s in (-1, 1):
        for a in np.linspace(52, 168, 9):
            q_ = pos(a, .053)
            c.add(ball(.0046, 9, .6), T(q_[0], s * .0165, q_[2]) @ AX["y" if s > 0 else "-y"], "brass")
    rg = np.random.default_rng(5)
    for i in range(1500):
        a = rg.uniform(A0 + 6, A1 - 8)
        y = rg.uniform(-.013, .013)
        L = (.088 + .020 * math.sin(math.radians(min(180, a)))) * rg.uniform(.88, 1.06)
        band = int((a - A0) / 21) % 2
        lean = math.radians(a + rg.normal(0, 4) + (12 if a > 150 else 0))
        p0 = pos(min(a, 176), .058) if a < 176 else pos(a, .052)
        d_ = np.array([math.cos(lean), y * 9 + rg.normal(0, .05), math.sin(lean)])
        sag = max(0, (a - 120) / 85) ** 1.5
        P = [p0 + np.array([0, y, 0]) + d_ * L * t * (1 + .55 * sag) + np.array([-.02 * sag * t * t, 0, -.10 * sag * t * t]) for t in (0, .35, .7, 1)]
        if a >= 176 or sag > .3:
            P[-1] = P[-1] + np.array([0, rg.normal(0, .006), 0])
        c.add(taper([tuple(q_) for q_ in P], .0023, .0007, 3), None, "soot" if band else "fabric")


def cloth(M, cat):
    """Heavy worn cloth: a tabard before, two skirts at the sides and one behind, gold borders, torn hems."""
    k = 1.24 if cat else 1.0
    D = .56 if not cat else .57
    zt = .985
    W = Shell(shape([(zt - D - .04, .02, 0, .250, .285, 2.3), (zt - D * .5, .016, 0, .200, .235, 2.4), (zt, .014, 0, .150, .176, 2.5)], s=(k, k * .97)), smooth=1.5)
    rg = np.random.default_rng(3)
    def panel(name, a0, w_, L, off, seed, torn=1.0, amp=.010, badge=None, flare=1.25, fringe=False, mat="fabric", tr=.012):
        p = M.part(name, (0, 0, .97), cloth=name.lower())
        f0 = W.map(a0, zt, 0, W.map(a0, zt).k)
        def f(x, y):
            x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
            q = np.clip(-y / L, 0, 1)
            fold = amp * q ** .7 * (np.sin(x * 52 + seed + 1.2 * np.sin(y * 7 + seed)) + .45 * np.sin(x * 117 + seed * 2 + y * 6)) + .0035 * np.sin(x * 19 + y * 31 + seed)
            P = f0(x * (1 - .0 * q), y)
            return P + normal(f0, x, y) * (fold + off)[..., None]
        f.k = f0.k
        hw0, hw1 = w_ / 2, w_ / 2 * flare
        hem = [(lerp(-hw1, hw1, t), -L - torn * (.012 * math.sin(t * 17 + seed) + rg.uniform(-.014, .010))) for t in np.linspace(0, 1, int(w_ / .010))]
        for _ in range(int(3 * torn)):  # long rips
            i = rg.integers(1, len(hem) - 1)
            hem[i] = (hem[i][0], hem[i][1] + rg.uniform(.03, .08))
        P = [(-hw0, 0)] + hem + [(hw0, 0)]
        side = unary_union([LineString([(s * hw0, .02), (s * hw1, -L - .08)]).buffer(tr) for s in (-1, 1)] + ([LineString([(-hw1, -L - .01), (hw1, -L - .01)]).buffer(tr)] if torn < .8 else []))
        moth = [Point(rg.uniform(-hw0 * .7, hw0 * .7), rg.uniform(-L * .95, -L * .6)).buffer(rg.uniform(.003, .007), 3) for _ in range(int(3 * torn))]
        rel(p, f, P, .0022, mat, bv=.0008, trim=.4, trimclip=side, trimmat="mesh", triml=.0008, back=.0014, two=True, grit=0, step=.011, holes=moth, wall=mat)
        if badge:
            badge(p, f)
        if fringe:
            for x in np.linspace(-hw1 * .97, hw1 * .97, int(w_ / .0045)):
                if rg.random() < .08:
                    continue
                q0 = f(np.array(x), np.array(-L + .004))
                l_ = rg.uniform(.034, .052)
                p.add(taper([tuple(q0), tuple(q0 + np.array([.002, rg.normal(0, .002), -l_ * .5])), tuple(q0 + np.array([rg.normal(0, .003), rg.normal(0, .004), -l_]))], .0024, .0017, 4), None, "mesh")
        return p, f
    line = lambda pts, w_=.0022: LineString(pts).buffer(w_, cap_style=2, join_style=2)
    def lozenges(p, f, y, w_):
        g = []
        for i in range(3):
            s = w_ * (1 - .28 * i)
            g.append(line([(-s, y - .010 * i), (0, y + s * .9 - .010 * i), (s, y - .010 * i), (0, y - s * .9 - .010 * i), (-s, y - .010 * i)]))
        g += [line([(-w_ * 1.5, y - w_ * .9), (-w_ * .5, y), (-w_ * 1.5, y + w_ * .3)]), line([(w_ * 1.5, y - w_ * .9), (w_ * .5, y), (w_ * 1.5, y + w_ * .3)])]
        emb(p, f, 0, 0, g, .0022, .0014, "mesh", 0, .010)
    def scrolls(p, f, y, w_):
        for s in (-1, 1):
            for x0, a0, sz, h_ in ((.012, 80, .055, 1), (.030, 20, .045, -1), (.050, 100, .040, 1)):
                pts = [(s * (x0 + q[0]), y + q[1]) for q in spiral(0, 0, a0, sz, 1.0, h_, 18)]
                emb(p, f, 0, 0, [line(pts, .0016)], .0022, .0013, "mesh", 0, .010)
    if cat:
        panel("Tabard", 0, .165, D + .065, .034, 1.0, 1.0, .008, lambda p, f: lozenges(p, f, -D + .085, .040), 1.10)
        for s, n in ((1, "SkirtL"), (-1, "SkirtR")):
            panel(n, s * 92, .230, D + .05, .004, 2.0 + s, .9, .012, lambda p, f: scrolls(p, f, -D + .02, .05), 1.35, tr=.015)
        panel("SkirtBack", 180, .290, D + .08, .004, 5.0, 1.1, .014, None, 1.35, tr=.015)
    else:
        def guardmark(p, f):
            emb(p, f, 0, -.290, orbit(.027), .0022, .0014, "mesh", 0, .008)
        panel("Tabard", -3, .150, D - .105, .020, 1.0, 1.0, .007, lambda p, f: scrolls(p, f, -D + .14, .05), 1.12, fringe=True)
        panel("Stole", 36, .078, D - .21, .032, 3.0, .2, .004, guardmark, 1.02, fringe=True, tr=.007)
        for s, n in ((1, "SkirtL"), (-1, "SkirtR")):
            panel(n, s * 100, .200, D + .035, .006, 2.0 + s, 1.0, .012, lambda p, f: scrolls(p, f, -D + .04, .05), 1.45, tr=.013)
        panel("SkirtBack", 180, .230, D + .06, .010, 5.0, 1.2, .013, None, 1.35, tr=.013)
