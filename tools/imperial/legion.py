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
IVORY, RED, NAVY, GOLD = (184, 170, 143), (112, 22, 23), (32, 40, 60), (132, 102, 62)
PAL = {
    "armour": dict(scan="PaintedMetal004", tile=0.45, tint=IVORY, detail=0.35, rough=0.52, rvar=0.8, paint=1, bump=0.00012),
    "shell": dict(scan="PaintedMetal009", tile=0.40, tint=RED, detail=0.5, rough=0.48, rvar=0.8, paint=1, bump=0.00012),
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
# the janissaries of the second picture, built on the same two bodies of armour. heavy: the bulky one. head: goggles or a steel plate over the eyes.
# swap: (parts by the start of their name, from, to); off: things of the parent suit it does without.
FAMILY = {
    "Breaker": dict(heavy=1, head="goggles", steel=0, stripe="shell", mask="armour", cans=1, sash=1, plates=1, cloth=("Tabard", "SkirtL", "SkirtR", "SkirtBack"), swap=[(("Vambrace",), "armour", "shell")], keep=("VambraceL",), arch=0),
    "Trooper": dict(heavy=0, head="goggles", steel=1, stripe=None, mask="steel", cans=0, off=("Sash", "ThighNavy", "Wrap"), cloth=(), swap=[(("Thigh",), "frame", "armour"), (("UpperArm",), "frame", "carbon"), (("Greave", "Boot"), "frame", "gun"), (("Pack",), "frame", "armour")]),
    "Assault": dict(heavy=1, head="plate", steel=1, stripe=None, mask="gun", cans=0, plates=1, missiles=1, cloth=(), swap=[(("PauldronL",), "armour", "shell"), (("Knee", "Greave", "Boot"), "armour", "shell")], arch=0),
    "Gunner": dict(heavy=0, head="plate", steel=1, stripe="shell", mask="gun", cans=1, webbing=1, off=("Sash",), cloth=("Tabard", "SkirtL", "SkirtR", "SkirtBack"), rag=1,
                   swap=[(("Chest", "Gorget", "Pauldron", "Vambrace", "Elbow", "Knee", "Greave", "Boot", "Harness", "Hand"), "armour", "shell"), (("Thigh", "UpperArm", "Pack"), "frame", "gun"), (("Greave", "Boot"), "frame", "gun")]),
}
FAM = FAMILY.get(SUIT, {})
OFF = FAM.get("off", ())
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


ARM = 1.13 if SUIT == "Cataphract" or FAM.get("heavy") else 1.05  # an elite's arms, against the body's own: the pictures' elbows stand clear of the chest


def long_arms(B, k):
    """Longer arms on the same body: joints pushed out along the limb, the skin goes with them. dress.py does the same to the rig."""
    for s in "lr":
        ids = lambda n: B.bones.index(n + "_" + s)
        U, L, H = (B.heads[ids(n)].copy() for n in ("upperarm", "lowerarm", "hand"))
        d1, d2 = (L - U) * (k - 1), (L - U) * (k - 1) + (H - L) * (k - 1)
        for i, n in enumerate(B.bones):
            q = i
            while q >= 0 and q not in (ids("hand"), ids("lowerarm")):
                q = int(B.parents[q]) if int(B.parents[q]) != q else -1
            if q >= 0:
                d = d2 if q == ids("hand") else d1
                B.heads[i] += d
                B.tails[i] += d
                B.v += B.w[:, i:i + 1] * d


def region(f, ok, n=96, R=.55, m=400):
    """The outline of where a test on the 3D place holds, seen from the map's middle outwards."""
    t = np.linspace(0, 2 * math.pi, n, endpoint=False)[:, None]
    q = np.linspace(0, R, m)[None]
    P = f(q * np.cos(t), q * np.sin(t))
    bad = ~ok(P[..., 0], P[..., 1], P[..., 2])
    j = np.where(bad.any(1), bad.argmax(1), m - 1)
    d = q[0][np.maximum(j - 1, 0)]
    return Polygon(np.stack([d * np.cos(t[:, 0]), d * np.sin(t[:, 0])], 1)).buffer(0).simplify(.0012)


def build():
    B = Body(BODY)
    M = Model(f"Concord{SUIT}")
    M.body, M.palette = B, PAL
    cat = SUIT == "Cataphract" or bool(FAM.get("heavy"))
    long_arms(B, ARM)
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
    if cat:
        # under plate: wide at the ribs, an arch cut for the belly, slits at its sides
        arch = [(.085 * math.sin(math.radians(a)) * 2.0, -.150 + .150 * math.cos(math.radians(a))) for a in np.linspace(0, 82, 10)]
        und = [(0, 0)] + arch[1:] + [(.200, -.150), (.262, -.105), (.300, -.030), (.270, .050), (0, .060)]
        slit = [aff.translate(aff.rotate(rect(-.0068, -.030, .0068, .030), -32), sg * (.205 + i * .024), -.062) for sg in (-1, 1) for i in range(3)]
        rel(c, C.map(0, 1.28, .006), chamfer(mirror(und), .010), .018, "armour", bv=.0065, fields=[(v, -.009, "gun", .002) for v in slit], back=.022, rivets=[(sg * x, y) for sg in (-1, 1) for x, y in ((.268, -.085), (.190, -.136))], rr=.005,
            grooves=[[(sg * .118, -.030), (sg * .175, -.020), (sg * .285, -.010)] for sg in (-1, 1)])
        # breastplate: a trapezoid standing well proud, its lower edge stepped up in the middle
        half = [(0, .012), (.044, .012), (.070, -.006), (.170, -.022), (.236, .030), (.250, .085), (.214, .150), (.130, .192), (0, .186)]
        rel(c, C.map(0, 1.28, .020), chamfer(mirror(half), .011), .024, "armour", bv=.0085, back=.034, two=True, gw=.0032, gd=.0028,
            grooves=[[(-.250, .070), (-.200, .060), (-.166, -.020)], [(.250, .070), (.200, .060), (.166, -.020)]],
            rivets=[(sg * x, y) for sg in (-1, 1) for x, y in ((.030, .176), (.078, .177), (.122, .176), (.224, .040), (.180, -.006))] + [(0, .176)], rr=.0055)
    else:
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
        insignia(c, f, 0, .108, .044, .044, .006, stand_in=orbit(.044))
        emb(c, f, 0, .106, [Polygon([(0, .015), (.009, 0), (0, -.015), (-.009, 0)])], .049, .004, "shell")
        MARKS[-1]["old"] = (MARKS[-1]["old"][0], len(c.bm.verts))  # the red stone belongs to the stand-in
    else:
        insignia(c, f, .0, .066, .028, .009, .006, stand_in=orbit(.028))
    # belly: lames in a barrel, the under-suit's bellows between
    nl = 4 if cat else 3
    for i in range(nl):
        z1 = (1.268 if cat else 1.172) - (.062 if cat else .046) * i
        fb = C.map(0, z1 - .026, (-.010 if cat else .003) - .004 * i)
        hw = (.150 - .012 * i) * w
        rel(c, fb, chamfer([(-hw, -.020), (-hw * .55, -.031), (hw * .55, -.031), (hw, -.020), (hw * .96, .026 + .010 * cat), (-hw * .96, .026 + .010 * cat)], .007), .008, "armour", bv=.003, back=.012, rivets=[(-hw * .88, .002), (hw * .88, .002)],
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
    gt = 1.548 if cat else 1.512
    if cat:  # a wide open ring the helmet sits down into, higher behind
        Gg = Shell([(1.42, .016, 0, .172, .196, 2.2), (1.49, .012, 0, .180, .186, 2.1), (1.58, .002, 0, .182, .184, 2.05), (1.70, -.010, 0, .184, .184, 2.05)], smooth=.6)
    else:
        Gg = Shell([(1.440, .012, 0, .150, .165, 2.3), (1.480, .018, 0, .146 * .94, .142 * .96, 2.2), (1.60, .030, 0, .150 * .84, .128 * .90, 2.1)], smooth=.6)
    g = M.part("Gorget", (0, 0, 1.47), bone="spine_03")
    kc = Gg.map(0, 1.50).k
    hg = gt - 1.50
    top = lambda x: hg - (.022 if cat else .012) * math.exp(-(x / (.030 if cat else .045)) ** 4) + (.100 * min(1, abs(x) / .50) ** 1.5 if cat else .016 * min(1, abs(x) / .22) ** 2)
    L_ = math.pi * kc * .985
    xs = np.linspace(-L_, L_, 61)
    out = [(x, -.050 + .012 * math.cos(x / kc)) for x in xs] + [(x, top(x)) for x in xs[::-1]]
    slits = [rect(-.0045 + x, -.022, .0045 + x, .020) for x in ((-.088, -.070, .070, .088) if cat else ())]
    rel(g, Gg.map(0, 1.50), out, .012 if cat else .008, "armour", bv=.0042, back=.006, two=True, fields=[(q, -.008, "gun", .001) for q in slits] + [(LineString([(x, top(x) - .014) for x in xs]).buffer(.0016), -.002, None)],
        grooves=[[(s * .115, -.05), (s * .105, .08)] for s in (-1, 1)], rivets=[(x, -.040 if cat else -.026) for x in np.linspace(-.20, .20, 8)], rr=.0045, step=.014)
    Shell([(1.42, .010, 0, .080, .085, 2.1), (1.50, .022, 0, .075, .074, 2.1), (1.60, .040, 0, .078, .068, 2.1)]).tube(g, 1.42, 1.60, "rubber", 0, 40, ribs=9, amp=.005)
    if cat:
        g.add(lathe([(.060, .0), (.120, .004), (.172, .012), (.172, -.01), (.060, -.01)], 48), T(.010, 0, 1.475), "rubber")
    if cat:  # two fat hoses from the collar down into the chest
        for s in (-1, 1):
            q = Side(g, s)
            so = on(C.map(37, 1.425), 0, 0, .042)
            n_ = np.array(so.col[2][:3])
            o_ = np.array(so.translation)
            hose(q, [tuple(Gg.at(68, 1.590, -.004)), tuple(Gg.at(60, 1.585, .030)), tuple(Gg.at(50, 1.545, .050)), tuple(o_ + n_ * .052 + (0, .012, .048)), tuple(o_ + n_ * .040 + (0, .002, .016)), tuple(o_ + n_ * .012)], .0215, "rubber", .0115)
            q.add(lathe([(.046, -.006), (.049, .004), (.046, .012), (.036, .014), (.034, .026), (.028, .034), (.018, .036)], 32), so, "steel")
            for t_ in range(6):
                q.add(cyl(.0036, .004, .0006, 8), so @ T(.041 * math.cos(t_ * 1.047), .041 * math.sin(t_ * 1.047), .013), "gun")
    pack(M, C, cat)
    shoulders(M, C, Sh, cat)
    if not cat:
        harness(M, C)
    elif FAM.get("sash"):
        sash_(M.part("Harness", (0, 0, 1.3), bone="spine_03"), C, .068, .056)
    if FAM.get("webbing"):
        webbing(M, C)
    belt(M, cat)
    arms(M, B, Sh, El, Wr, cat)
    legs(M, Hi, Kn, An, cat)
    (family_helmet if FAM else helmet)(M, cat)
    if cat:
        g_ = 1.13
        for n_ in HEAD:
            if n_ in M.parts:
                grow = T(.030, 0, 1.545) @ S(g_, g_, g_) @ T(-.042, 0, -1.545)
                M.parts[n_].bm.transform(grow)
                for q in MARKS:
                    if q["part"] is M.parts[n_]:
                        q["moved"] = grow
    cloth(M, cat)
    if FAM.get("missiles"):
        missiles(M, C)
    for names, a_, b_ in FAM.get("swap", ()):
        for n_, q_ in M.parts.items():
            if n_.startswith(names):
                for f_ in q_.bm.faces:
                    if f_.material_index in (MI[a_], MI[a_] + 100):
                        f_.material_index += MI[b_] - MI[a_]
    if FAM.get("stripe") and SUIT == "Breaker":  # the left arm stays ivory
        for f_ in M.parts["VambraceL"].bm.faces:
            if f_.material_index in (MI["shell"], MI["shell"] + 100):
                f_.material_index += MI["armour"] - MI["shell"]
    u = M.part("Under", (0, 0, 1), skin=1)
    Fa = np.linalg.norm(El - Sh)
    skin_suit(u, B, dict(Sh=Sh, ax=(El - Sh) / Fa, L=Fa, Hi=Hi, Kn=Kn), 1.0)
    for f_ in u.bm.faces:
        if f_.material_index in (MI["mesh"], MI["mesh"] + 100):
            f_.material_index += MI["carbon"] - MI["mesh"]
        if f_.material_index in (MI["polymer"], MI["polymer"] + 100):
            f_.material_index += MI["rubber"] - MI["polymer"]
    M.info_mud, M.dirt, M.chips, M.edge_reach, M.lift = .20, .95, .02, .0030, 0
    M.muzzles, M.fx, M.grit, M.flake = [], {}, 1.0, .40
    if cat:
        M.decals = [("EXT-VENT", "Pack", (-.36, .0, 1.475), "-x", .012)]
    else:
        M.decals = [("EXT-02", "Gorget", tuple(np.array(Gg.at(8, 1.492, .008))), "x", .009), ("EXT-VENT", "ThighL", tuple(np.array(Hi) + (.115, .03, -.31)), "x", .009), ("C-117", "Chest", tuple(C.at(24, 1.36, .009)), "x", .010)]
        if SUIT == "Guard":  # on one leg only: the other is its mirror image
            M.decals += [("PLASTEEL", "GreaveL", tuple(np.array(G_AT[0]) + (.004, .040, .100)), "x", .007), ("COMP-IV", "GreaveL", tuple(np.array(G_AT[0]) + (.004, .040, .091)), "x", .007)]
    M.worn = dict(scale=1.09 if cat else 1.0, sole=.055 if cat else .022, arm=.078 if cat else .030, leg=.078 if cat else .022, hand=1.36 if cat else 1.05, long=ARM)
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
        p.add(loft([(-.03, .150, 1.17, 1.66, 5), (.04, .170, 1.15, 1.715, 5), (.12, .165, 1.16, 1.720, 5), (.17, .130, 1.20, 1.67, 5)], 36, 5, sub=3), T(x0 - .02, 0, 0) @ S(-1, 1, 1), "armour")
        m = fr(x0 - .180, 0, 1.40, 180)
        slab(p, m, chamfer([(-.118, -.205), (.118, -.205), (.132, -.120), (.132, .200), (.095, .255), (-.095, .255), (-.132, .200), (-.132, -.120)], .014), .014, "armour", bv=.005, back=.030, rivets=.085, rin=.014, rr=.0052, gw=.0034, gd=.003,
             grooves=[[(-.132, .095), (-.05, .095), (-.03, .120), (.03, .120), (.05, .095), (.132, .095)], [(-.132, -.100), (.132, -.100)]],
             fields=[(rect(-.075, -.075 + .024 * i, .075, -.062 + .024 * i), -.010, "gun") for i in range(6)] + [(rect(x - .012, -.180, x + .012, -.125), -.006, "gun") for x in (-.06, 0, .06)])
        insignia(p, plane(m), 0, .180, .036, .014, .005, stand_in=orbit(.036))
        for x in (-.105, .105):  # two exhausts, a grab rail between
            p.add(lathe([(.020, -.02), (.026, -.016), (.026, .030), (.022, .034), (.022, .010)], 28), m @ T(x, -.155, .014), "steel")
        p.tube([tuple((m @ T(x, y, z)).translation) for x, y, z in ((-.070, .235, .014), (-.070, .235, .040), (.070, .235, .040), (.070, .235, .014))], .0075, "gun", 12)
        for s in (-1, 1):
            q = Side(p, s)
            o = (x0 - .075, .262, 1.660)
            q.add(lathe([(0, -.115), (.045, -.108), (.078, -.082), (.095, -.040), (.099, 0), (.095, .040), (.078, .082), (.050, .104), (.046, .100), (0, .100)], 44), T(*o) @ R("z", 24) @ AX["x"], "armour")
            for z_ in (-.045, .040):
                q.add(lathe([(.094, -.007), (.1005, -.005), (.1005, .005), (.094, .007)], 44), T(*o) @ R("z", 24) @ AX["x"] @ T(0, 0, z_), "armour")
            q.add(lathe([(.045, .098), (.040, .106), (.036, .092), (0, .090)], 30), T(*o) @ R("z", 24) @ AX["x"], "gun")
            q.add(lathe([(.045, -.106), (.040, -.114), (.034, -.100), (0, -.098)], 30), T(*o) @ R("z", 24) @ AX["x"], "gun")
            q.add(box((.10, .14, .07), .012, 2), T(x0 - .07, .185, 1.640), "gun")
            hose(q, [(x0 - .12, .12, 1.22), (x0 - .10, .20, 1.17), (x0 + .02, .235, 1.18), (x0 + .09, .220, 1.24)], .015, "rubber", .011)
            q.add(box((.09, .035, .014), .003, 2), T(x0 - .075, .065, 1.722), "polymer")
        return
    # the guard's: one navy drum across the shoulders, a frame, a watching camera
    p.box((.075, .24, .24), (x0 - .035, 0, 1.33), "frame", .012, 3)
    slab(p, fr(x0 - .072, 0, 1.31, 180), chamfer([(-.095, -.09), (.095, -.09), (.095, .085), (-.095, .085)], .016), .007, "frame", rivets=.045, fields=[(rect(-.06, -.05 + .02 * i, .06, -.04 + .02 * i), -.005, "gun") for i in range(5)])
    y1 = .235
    p.lathe([(q_[0] * 1.30, q_[1]) for q_ in [(0, -y1), (.040, -y1), (.044, -y1 + .010), (.058, -y1 + .012), (.063, -y1 + .020), (.063, -.150), (.066, -.146), (.066, -.128), (.063, -.124), (.063, .124), (.066, .128), (.066, .146), (.063, .150), (.063, y1 - .020),
             (.058, y1 - .012), (.044, y1 - .010), (.040, y1), (0, y1)]], (x0 - .100, 0, 1.500), "y", "frame", 56)
    for s in (-1, 1):
        q = Side(p, s)
        q.add(lathe([(.080, -.016), (.094, -.013), (.094, .014), (.080, .018)], 48), T(x0 - .100, y1 - .022, 1.500) @ AX["y"], "steel")
        for i in range(6):
            q.add(box(((.106) * math.cos(math.radians(-50 + 20 * i)), 0.008, .008), .0015, 1), T(x0 - .100, y1 + .001, 1.500 + .0145 * (i - 2.5)), "gun")
        for y in (.03, .085):
            q.add(lathe([(.081, -.007), (.0865, -.005), (.0865, .005), (.081, .007)], 48), T(x0 - .100, y, 1.500) @ AX["y"], "steel")
        hose(q, [(x0 - .06, .10, 1.24), (x0 - .06, .17, 1.20), (x0 + .02, .195, 1.19), (x0 + .08, .185, 1.22)], .011, "rubber", .009)
    # camera on a post, over the left shoulder
    p.box((.016, .030, .060), (x0 - .060, .165, 1.605), "steel", .003)
    p.box((.030, .050, .014), (x0 - .060, .165, 1.587), "gun", .003)
    p.box((.095, .078, .058), (x0 - .050, .165, 1.655), "gun", .010, 3)
    p.box((.070, .084, .012), (x0 - .055, .165, 1.661), "steel", .003)
    p.box((.080, .060, .010), (x0 - .050, .165, 1.687), "gun", .003)
    m = fr(x0 - .002, .165, 1.657)
    lens(p, m @ T(-.016, -.004, 0), .011, "lamp", "steel", .008)
    for y in (.012, -.012):
        lens(p, m @ T(.020, y, 0), .006, "lamp", "steel", .006)


def shoulders(M, C, Sh, cat=True):
    """A dome cut flat at the hem and at the neck, broad gold on both edges, a second lame under it, a steel disc at the front corner."""
    if cat:
        c0, rad = np.array((.012, .300, 1.428)), np.array((.215, .200, .240))
        zh, slope, yi, zt, k = 1.405, .46, .150, 1.668, 1.0
    else:
        c0, rad = np.array((.012, .222, 1.392)), np.array((.140, .134, .150))
        zh, slope, yi, zt, k = 1.368, .55, .122, 1.542, .62
    for s, sd in ((1, "l"), (-1, "r")):
        p = Side(M.part("Pauldron" + sd.upper(), (Sh[0], Sh[1] * s, Sh[2]), bone="clavicle_" + sd, bone2="upperarm_" + sd, share=.35), s)
        e = ell(c0, rad, (.30, .80, .52), (0, -.5, .85))
        inner = lambda d: (lambda x, y, z: y - yi - (zt - z) * slope > d)
        cutz = lambda d: (lambda x, y, z: z > zh + d)
        both_ = lambda a, b_: region(e, lambda x, y, z: inner(a)(x, y, z) & cutz(b_)(x, y, z))
        full = both_(0, 0)
        p.add(ball(1, 28), T(*c0) @ S(*(rad * .90)), "rubber")
        face = "armour" if cat or s < 0 else "shell"
        if not cat:  # the guard's is cut up at the back and the front like a shell
            full = full.intersection(region(e, lambda x, y, z: z > zh + .035 * np.clip((np.abs(x) - .070) / .05, 0, 1)))
        marks = []
        if cat:  # painted on, not stuck on: the outline carried from its own flat place on to the plate's
            from scipy.spatial import cKDTree
            X, Y = np.meshgrid(np.linspace(-.5, .5, 501), np.linspace(-.5, .5, 501))
            KD = cKDTree(e(X, Y).reshape(-1, 3))
            fe = ell(c0, rad, (.70, .62, .46), (0, -.2, 1))
            for q in (sun(.105) if s > 0 else orbit(.082)):
                q = shapely.segmentize(q if hasattr(q, "buffer") else Polygon(q), .006)
                xy = np.array(q.exterior.coords)
                i_ = KD.query(fe(xy[:, 0], xy[:, 1] + .004))[1]
                marks.append((Polygon(np.stack([X.ravel()[i_], Y.ravel()[i_]], 1)).buffer(0), .0003, "brass" if s > 0 else "shell", .0004))
            if s > 0:
                xy = np.array(Point(0, 0).buffer(.032, 12).exterior.coords)
                i_ = KD.query(fe(xy[:, 0], xy[:, 1] + .004))[1]
                marks.append((Polygon(np.stack([X.ravel()[i_], Y.ravel()[i_]], 1)).buffer(0), .0, face, .0004))
        rel(p, e, full, .013 * (1 if cat else .75), face, bv=.0045, back=.010, two=True, fields=marks)
        if cat:
            insignia(p, lambda x, y, fe=fe: fe(x, y + .004), 0, .014, .068, .0130, .0065)
            MARKS[-1]["paint"] = [q if hasattr(q, "buffer") else Polygon(q) for q in (sun(.105) if s > 0 else orbit(.082))]
        # gold: an arch at the neck, a band round the hem, a thorn where they meet
        def corner(sx):  # the map place of the front (or back) lower corner
            X, Y = np.meshgrid(np.linspace(-.5, .5, 201), np.linspace(-.5, .5, 201))
            Q = e(X, Y)
            d = np.abs(Q[..., 2] - zh - .030 * k) + np.abs(Q[..., 1] - yi - (zt - Q[..., 2]) * slope - .050 * k) + np.where(Q[..., 0] * sx > 0, 0, 9)
            i = np.unravel_index(d.argmin(), d.shape)
            return X[i], Y[i]
        arch = full.difference(both_(.056 * k, -.5))
        hem = full.difference(both_(-.5, .040)) if cat else full.difference(full.buffer(-.020, join_style=2)).difference(full.difference(both_(.020, -.5)))
        for sx in (1, -1) if cat else ():
            x, y = corner(sx)
            v = np.array((-x, -y + .02))
            v /= np.linalg.norm(v)
            n_ = np.array((-v[1], v[0]))
            hem = hem.union(Polygon([(x - v[0] * .03 + n_[0] * .040, y - v[1] * .03 + n_[1] * .040), (x + v[0] * .062, y + v[1] * .062), (x - v[0] * .03 - n_[0] * .040, y - v[1] * .03 - n_[1] * .040)]).intersection(full.buffer(-.001)))
        lifted = lambda x, y: e(x, y) + normal(e, x, y) * .011 * (1 if cat else .75)
        lifted.k = e.k
        rel(p, lifted, hem, .010, "brass", bv=.0038, back=.012, two=True, rivets=.075 if cat else .055, rin=.018 if cat else .010, rr=.0058 if cat else .0045, rmat="brass", nick=.6)
        l2 = lambda x, y: e(x, y) + normal(e, x, y) * .013 * (1 if cat else .75)
        l2.k = e.k
        rel(p, l2, arch, .019 * (1 if cat else .8), "brass", bv=.0055, back=.030, two=True, rivets=.080 if cat else .060, rin=.028 * k, rr=.0062 if cat else .0048, rmat="brass", nick=.6, grooves=[])
        # the mark on the face of it
        fe = ell(c0, rad, (.66, .66, .46), (0, -.2, 1))
        if not cat:
            if s > 0:
                insignia(p, fe, 0, .002, .040, .0095, .0040, nr=.034, on_map=lambda x, y, fe=fe: fe(x, y + .006), stand_in=orbit(.040))
                emb(p, fe, 0, .002, laurel(.056, 9), .0095, .0030)
            else:
                slab(p, on(fe, .010, .0, .0095), chamfer([(-.018, -.026), (.018, -.026), (.018, .026), (-.018, .026)], .006), .007, "frame", rivets=[(0, .014), (0, -.014)], back=.004)
        # the lame under the hem
        if not cat:
            LL = Shell([(1.255, .012, .224, .118, .108, 2.2), (1.32, .012, .222, .128, .120, 2.2), (1.40, .012, .222, .132, .126, 2.2)])
            rel(p, LL.map(90, 1.342), chamfer([(-.205, .012), (-.170, -.030), (-.075, -.052), (.075, -.052), (.170, -.030), (.205, .012), (.215, .055), (-.215, .055)], .008), .008, "shell", bv=.003, trim=.012, triml=.004, back=.008, two=True, rivets=[(x, -.018) for x in (-.13, -.05, .05, .13)], rr=.0042)
            continue
        LL = Shell([(1.27, .012, .296, .196, .176, 2.1), (1.34, .012, .298, .204, .186, 2.1), (1.42, .012, .300, .208, .194, 2.1)])
        fl = LL.map(90, 1.350)
        rel(p, fl, chamfer([(-.355, -.030), (-.300, -.052), (.300, -.052), (.355, -.030), (.375, .058), (-.375, .058)], .012), .010, "armour", bv=.0045, back=.012, two=True, rivets=[(x, -.026) for x in (-.27, -.09, .09, .27)], rr=.005, grooves=[[(x, .058), (x * 1.02, -.052)] for x in (-.16, .16)])
        # the disc and its fork to the breast
        m = fr(.232, .222, 1.392, 16)
        p.add(lathe([(.050, -.05), (.052, .004), (.049, .012), (.040, .012), (.038, .004), (.024, .004), (.021, .016), (.012, .018), (0, .018)], 40), m, "steel")
        for i in range(10):
            a = math.radians(36 * i)
            p.add(box((.010, .0065, .008), .0012, 1), m @ R("z", 36 * i) @ T(.031, 0, .006), "gun")
        p.add(box((.050, .09, .05), .010, 2), T(.180, .205, 1.392), "gun")


def sash_(c, C, off, wd):
    """Folded cloth over the right shoulder, down to the left hip."""
    # sash: over the right shoulder, down to the left hip, folded cloth
    ang = [(-155, 1.44), (-105, 1.482), (-60, 1.470), (-38, 1.40), (-22, 1.32), (2, 1.23), (30, 1.14), (52, 1.07), (70, 1.02)]
    from scipy.interpolate import CubicSpline
    t = np.arange(len(ang))
    CS = CubicSpline(t, np.array([tuple(C.at(a, z_, off if i > 2 else off + .012)) for i, (a, z_) in enumerate(ang)]))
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
    rel(c, f, [(-wd, -L / 2), (wd, -L / 2), (wd, L / 2), (-wd, L / 2)], .003, "fabric", bv=.001, trim=.006, trimmat="mesh", triml=.0008, back=.003, two=True, grit=0, step=.010)
    y0 = L * .5 - L * (3.75 / 8)
    insignia(c, f, 0, y0 + .012, .026, .003, .0014, kind="cloth", mat="mesh", stand_in=orbit(.026), step=.008)


def webbing(M, C):
    """The machine gunner's load: two broad webbing straps, ammunition pouches in a row under the chest, one high on the right."""
    c = M.part("Webbing", (0, 0, 1.3), bone="spine_03")
    for s in (-1, 1):
        q = Side(c, s)
        ang = [(34, 1.10, .020), (31, 1.20, .024), (30, 1.300, .024), (31, 1.375, .024), (36, 1.425, .026), (55, 1.470, .030), (100, 1.484, .028), (138, 1.462, .022), (152, 1.40, .020)]
        P = [tuple(C.at(a, z_, o)) for a, z_, o in ang]
        N = [tuple(np.array(C.at(a, z_, o + .02)) - np.array(C.at(a, z_, o))) if i < 5 or i > 6 else (0, .3, 1) for i, (a, z_, o) in enumerate(ang)]
        strap(q, P, N, .052, .007, "polymer")
        buckle(q, on(C.map(30.5, 1.345), 0, 0, .031), .064, .046)
        slab(q, on(C.map(30.5, 1.405), 0, 0, .031), chamfer([(-.024, -.018), (.024, -.018), (.024, .018), (-.024, .018)], .004), .006, "gun", bv=.002, back=.003, rivets=[(-.015, 0), (.015, 0)], rr=.0036)
    A = list(range(-66, 67, 12))
    strap(c, [tuple(C.at(a, 1.195, .020)) for a in A], [tuple(np.array(C.at(a, 1.195, .05)) - np.array(C.at(a, 1.195, 0))) for a in A], .044, .006, "polymer")
    for a in (22, 38, 54, -52):
        pouch(c, on(C.map(a, 1.185), 0, 0, .026), .054, .084, .036)
    pouch(c, on(C.map(-31, 1.305), 0, 0, .031), .058, .092, .038)


def missiles(M, C):
    """Six short rockets in a box on the right shoulder, on a turning post."""
    x0 = float(C.at(180, 1.32)[0])
    p = M.part("Launcher", (x0 + .06, -.27, 1.80), bone="spine_03")
    o = (x0 + .075, -.285, 1.862)
    p.lathe([(.050, 0), (.050, .018), (.036, .024), (.030, .080), (.036, .086), (.036, .096), (0, .098)], (o[0], o[1], 1.690), "z", "gun", 36)
    for s in (-1, 1):
        p.box((.060, .016, .080), (o[0], o[1] + s * .050, 1.805), "gun", .005)
        p.cyl(.017, .010, (o[0], o[1] + s * .060, 1.825), "y", "steel", .002, 24)
    p.box((.215, .222, .142), (o[0] - .010, o[1], o[2]), "armour", .020, 2)
    for s, F in ((1, LEFTF), (-1, RIGHTF)):
        slab(p, F(o[0] - .010, o[1] + s * .111, o[2]), chamfer([(-.088, -.052), (.088, -.052), (.088, .052), (-.088, .052)], .014), .007, "armour", bv=.003, back=.004, rivets=.055, rin=.009, fields=[(rect(-.055, -.030 + .016 * i, .02, -.022 + .016 * i), -.005, "gun", .001) for i in range(4)])
    m = fr(o[0] + .098, o[1], o[2])
    slab(p, m, chamfer([(-.115, -.076), (.115, -.076), (.115, .076), (-.115, .076)], .022), .020, "gun", bv=.005, back=.030, rivets=[(a * .100, b * .058) for a in (-1, 1) for b in (-1, 1)], rr=.0048)
    for i in range(3):
        for j in range(2):
            q = m @ T((i - 1) * .066, (j - .5) * .062, .020)
            p.add(lathe([(.0235, -.004), (.0285, -.002), (.0285, .008), (.0250, .011), (.0235, .004)], 32), q, "steel")
            p.add(lathe([(.0230, .002), (.0215, .008), (.0130, .017), (0, .020)], 28), q, "shell")
            p.add(ball(.0036, 10, .7), q @ T(0, 0, .0200), "lamp")
    slab(p, T(o[0] - .010, o[1], o[2] + .071), rect(-.070, -.080, .070, .080), .007, "armour", bv=.003, back=.004, rivets=.06, rin=.010, grooves=[[(-.07, 0), (.07, 0)]])
    hose(p, [(o[0] - .110, o[1] + .03, o[2] - .04), (o[0] - .165, o[1] + .05, o[2] - .10), (o[0] - .140, o[1] + .09, 1.74), (o[0] - .09, o[1] + .14, 1.70)], .012, "rubber", .009)


LEFTF, RIGHTF = (lambda x, y, z: T(x, y, z) @ Matrix(((-1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))), (lambda x, y, z: T(x, y, z) @ Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))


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
    if "Sash" not in OFF:
        sash_(c, C, .018, .038)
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
    k = 1.28 if cat else 1.0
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
    if not cat and "Wrap" not in OFF:  # red wrap over the belt's top edge
        sheet(p, lambda u, v: W.at(360 * u, 1.004 + .034 * v, .010 + .006 * math.sin(v * 9 + u * 40) * math.sin(math.pi * v)), 60, 8, .004, "fabric", closed=True, edge=0, bead=0, edgemat="fabric")
    # buckle
    m = on(f, 0, 0, .007)
    slab(p, m, chamfer([(-.046, -.034), (.046, -.034), (.046, .034), (-.046, .034)], .010), .009, "brass" if not cat else "armour", bv=.003, trim=.005, triml=.002, rivets=[(x, y) for x in (-.036, .036) for y in (-.024, .024)], rr=.003)
    insignia(p, f, 0, .003, .030, .016, .005, nr=.0195, stand_in=[aff.translate(Polygon(q) if not hasattr(q, "buffer") else q, 0, -.003) for q in sun(.030)], cover=[(ball(.011, 16, .7), m @ T(0, 0, .013), "brass")])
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
            rel(q, fh, chamfer([(-.080, .085), (-.088, -.040), (-.050, -.098), (.062, -.110), (.088, -.030), (.080, .085)], .014), .011, "armour", bv=.004, rivets=.06, rin=.0075, rr=.0036, back=.010, two=True,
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
    g_ = ARM
    m = limb(El, Sh, (1, 0, 0))
    LU = np.linalg.norm(Sh - El)
    U = Shell(shape([(-.02, 0, 0, .054, .054, 2.2), (.05, .002, 0, .060, .060, 2.3), (.14, .004, .002, .066, .066, 2.3), (.27, .004, 0, .068, .066, 2.2)], s=(k, k)), m)
    U.h *= g_
    a = M.part("UpperArmL", tuple(Sh), bone="upperarm_l")
    U.tube(a, -.005, .25 * g_, "rubber", -.002, 40, ribs=12, amp=.005)
    rel(a, U.map(92, .115 * g_), chamfer([(-.090 * k, .062), (-.096 * k, -.022), (-.050 * k, -.060), (.055 * k, -.060), (.096 * k, -.018), (.090 * k, .062)], .012), .008, "armour" if cat else "frame", bv=.0035, rivets=.05, back=.010,
        grooves=[[(-.03 * k, .062), (-.03 * k, .01), (.03 * k, .01), (.03 * k, .062)]], two=True)
    rel(a, U.map(272, .10 * g_, .001), chamfer([(-.055 * k, .040), (-.05 * k, -.045), (.05 * k, -.045), (.055 * k, .040)], .010), .006, "armour" if cat else "frame", rivets=.06, back=.008)
    strap(a, [tuple(U.at(t, .166, .010)) for t in range(0, 361, 45)], [tuple(np.array(U.at(t, .166, .05)) - np.array(U.at(t, .166, 0))) for t in range(0, 361, 45)], .020)
    M.like("UpperArmR", "UpperArmL", MIRROR, (Sh[0], -Sh[1], Sh[2]), bone="upperarm_r")
    # elbow
    mf = limb(Wr, El, (1, 0, 0))
    F = Shell(shape([(-.01, 0, 0, .047, .044, 2.4), (.05, 0, 0, .054, .051, 2.6), (.13, .002, .002, .066, .062, 2.7), (.21, .002, .002, .072, .066, 2.6), (.27, 0, 0, .062, .058, 2.4)], s=(k * .96, k * .96)), mf)
    F.h *= g_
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
        f = F.map(90, .125 * g_)
        rel(v, f, chamfer([(-per * .55, .085), (-per * .55, -.082), (-per * .30, -.104), (per * .30, -.104), (per * .55, -.082), (per * .55, .085), (per * .2, .110), (-per * .2, .110)], .010), .009, "armour", bv=.0038, back=.010, two=True, rivets=.075,
            grooves=[[(-per * .55, .035), (-per * .33, .02), (-per * .33, -.104)], [(per * .55, .035), (per * .33, .02), (per * .33, -.104)]])
        red = "shell" if not cat else "armour"
        rel(v, F.map(90, .125 * g_, .009), chamfer([(-.034 * k, .080), (-.030 * k, -.075), (.030 * k, -.075), (.034 * k, .080)], .010), .007, red, bv=.003, back=.004, rivets=[(x, y) for x in (-.022 * k, .022 * k) for y in (-.064, .068)])
        lit(v, on(F.map(90, .125 * g_, .016), 0 if not cat else -.004, .012 if not cat else -.004, .002, 90), .046 * k, .026 * k * (1.25 if cat else 1))
        v.add(box((.030, .012, .006), .002, 2), on(F.map(90, .125 * g_, .016), 0, -.040, .003), "brass")
        rel(v, F.map(270, .12 * g_), chamfer([(-per * .40, .080), (-per * .40, -.075), (per * .40, -.075), (per * .40, .080)], .012), .007, "armour", back=.010, rivets=.09)
        if cat:
            f = F.map(90, .012)
            rel(v, f, [(-per * .98, -.019), (per * .98, -.019), (per * .98, .019), (-per * .98, .019)], .014, "brass", bv=.004, rivets=[(x, 0) for x in np.linspace(-per * .85, per * .85, 9)], rmat="brass", back=.012, two=True)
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
    k = 1.40 if cat else 1.0
    LT, LC = np.linalg.norm(Hi - Kn), np.linalg.norm(Kn - An)
    m = limb(Kn, Hi, (1, 0, 0))
    H = Shell(shape([(0, .000, .006, .076, .074, 2.3), (.10, .012, .002, .090, .080, 2.4), (.22, .024, -.006, .104, .090, 2.4), (.33, .026, -.012, .112, .094, 2.4), (.43, .024, -.016, .112, .090, 2.3)], s=(k * .98, k)), m)
    t = M.part("ThighL", tuple(Hi), bone="thigh_l")
    H.tube(t, .02, .40, "carbon" if not cat else "rubber", -.006, 44, ribs=10, amp=.005)
    f = H.map(22, .215)
    rel(t, f, chamfer([(-.090 * k, .120), (-.100 * k, .000), (-.075 * k, -.130 if not cat else -.060), (.090 * k, -.130 if not cat else -.060), (.122 * k, -.020), (.112 * k, .135), (.02, .150)], .014), .009 if not cat else .012, "frame" if not cat else "armour", bv=.0040, back=.012, two=True, rivets=.085, rin=.012,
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
    if cat and not FAM.get("plates"):
        e = ell((Kn[0] - .002, Kn[1], Kn[2] + .012), (.160, .138, .142), (1, 0, .05), (0, 0, 1))
        rel(n, e, Point(0, 0).buffer(.165, 14), .012, "armour", bv=.005, back=.014, two=True)
        e2 = ell((Kn[0] + .004, Kn[1], Kn[2] + .014), (.216, .178, .178), (1, 0, .05), (0, 0, 1))
        P = [(.192 * math.cos(math.radians(a)), .192 * math.sin(math.radians(a))) for a in np.linspace(10, 170, 21)] + [(.140 * math.cos(math.radians(a)), .140 * math.sin(math.radians(a))) for a in np.linspace(168, 12, 21)]
        rel(n, e2, P, .014, "brass", bv=.004, rivets=.045, rin=.012, back=.020, two=True, rr=.0045)
    else:
        g = 1.48 if cat else 1.0
        e = bow(ell((Kn[0] - .010, Kn[1], Kn[2] + .012), (.108 * g, .092 * g, .110 * g), (1, 0, .05), (0, 0, 1)), lambda x, y: .010 * np.exp(-(x / (.022 * g)) ** 2) * (1 + y * 5))
        rel(n, e, chamfer([(a_ * g, b_ * g) for a_, b_ in [(-.056, .086), (-.086, .030), (-.076, -.060), (-.040, -.086), (.040, -.086), (.076, -.060), (.086, .030), (.056, .086)]], .012), .010 * (1.3 if cat else 1), "armour", bv=.0045, rivets=[(s * x * g, y * g) for s in (-1, 1) for x, y in ((.048, .070), (.066, -.046), (.034, -.072))], back=.014, two=True,
            grooves=[[(a_ * g, b_ * g) for a_, b_ in l_] for l_ in [[(-.086, .03), (-.05, .012), (.05, .012), (.086, .03)], [(-.034, .086), (-.03, .060), (.03, .060), (.034, .086)]]], fields=[(LineString([(-.056 * g, .086 * g), (.056 * g, .086 * g)]).buffer(.006), .0006, "shell", .0005)] if not cat else [(rect(-.018, .020, .018, .030), -.006, "gun")])
        if SUIT == "Guard":  # the first picture's knee: a stepped shield on the plate, a crimson rim, a lip above and below
            o_ = Polygon([(-.056, .086), (-.086, .030), (-.076, -.060), (-.040, -.086), (.040, -.086), (.076, -.060), (.086, .030), (.056, .086)])
            rel(n, bow(e, lambda x, y: .0095), chamfer([(-.040, .058), (-.060, .022), (-.050, -.046), (-.024, -.064), (.024, -.064), (.050, -.046), (.060, .022), (.040, .058)], .008), .0055, "armour", bv=.0035, back=.004,
                grooves=[[(-.060, -.004), (-.022, -.014), (.022, -.014), (.060, -.004)], [(0, -.014), (0, -.064)]], fields=[(rect(-.017, .034, .017, .043), -.004, "gun"), (chamfer([(-.030, .026), (-.036, .002), (.036, .002), (.030, .026)], .004), .0016, None)],
                rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.042, .040), (.046, -.034))], rr=.0036)
            rel(n, bow(e, lambda x, y: .0100), o_.buffer(-.002).difference(o_.buffer(-.0105)).intersection(rect(-.2, .012, .2, .2)), .0016, "shell", bv=.0008, back=.002, grit=.4)
            for s in (-1, 1):  # small bolted lugs that hold the plate to the hinge
                rel(n, bow(e, lambda x, y: .0085), chamfer([(s * .066, .012), (s * .092, .016), (s * .094, -.026), (s * .066, -.022)], .004), .006, "gun", bv=.002, back=.006, rivets=[(s * .080, -.004)], rr=.0050)
        if cat and SUIT == "Breaker":  # a gold lip over the plate
            e2 = ell((Kn[0] + .002, Kn[1], Kn[2] + .014), (.108 * g + .012, .092 * g + .010, .110 * g + .012), (1, 0, .05), (0, 0, 1))
            rel(n, e2, chamfer([(-.150, .060), (-.090, .148), (.090, .148), (.150, .060), (.120, .040), (.066, .112), (-.066, .112), (-.120, .040)], .008), .012, "brass", bv=.004, rivets=.055, rin=.014, back=.016, two=True, rr=.0048)
    M.like("KneeR", "KneeL", MIRROR, (Kn[0], -Kn[1], Kn[2]), bone="calf_r", bone2="thigh_r", share=.5)
    # greave
    mc = limb(An, Kn, (1, 0, 0))
    if cat:
        rows = [(-.03, .000, .002, .172, .158, 2.4), (.05, -.004, .002, .158, .146, 2.4), (.16, -.012, .004, .138, .132, 2.4), (.28, -.016, .006, .138, .134, 2.4), (.40, -.014, .004, .142, .138, 2.4)]
        if FAM.get("plates"):  # less of a bell
            rows = [(a_, b_, c_, d_ * f_, e_ * f_, p_) for (a_, b_, c_, d_, e_, p_), f_ in zip(rows, (.88, .90, .95, .97, .97))]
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
        ww = .030 if not cat else .056
        rel(g, kf, chamfer([(-ww, yy[0]), (ww, yy[0] - s * .014), (ww * 1.1, yy[1] - .02), (ww * .4, yy[1] + .01), (-ww, yy[1])], .008), .005, "armour", bv=.0025, back=.004, rivets=[(-ww * .7, yy[0] + .012), (ww * .7, yy[0] + .012), (-ww * .6, yy[1] - .014)], rr=.0036,
            grooves=[[(-ww, yy[0] + .075), (0, yy[0] + .085), (ww * 1.05, yy[0] + .070)]], fields=[(rect(-ww * .6, yy[0] + .030 + .012 * i, ww * .6, yy[0] + .036 + .012 * i), -.0035, "gun") for i in range(3)])
    if SUIT == "Guard":  # the shin's long middle ridge in two steps, bolted side straps, an open hatch with its latch, a lower shield
        top = bow(key, lambda x, y: .0100)
        rel(g, top, chamfer([(-.030, .086), (-.040, .030), (-.026, -.080), (-.020, -.128), (.020, -.128), (.026, -.080), (.040, .030), (.030, .086)], .005), .0060, "armour", bv=.0040, back=.003,
            grooves=[[(-.040, .030), (-.014, .018), (.014, .018), (.040, .030)], [(-.024, -.080), (0, -.092), (.024, -.080)]], fields=[(chamfer([(-.013, .070), (-.016, .030), (.016, .030), (.013, .070)], .003), .0020, None), (rect(-.010, -.070, .010, -.064), -.0035, "gun"), (rect(-.010, -.058, .010, -.052), -.0035, "gun")],
            rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.022, .074), (.028, .004), (.013, -.116))], rr=.0032)
        for s in (-1, 1):
            rel(g, top, chamfer([(s * .048, .070), (s * .084, .084), (s * .088, .034), (s * .054, .020)], .004), .0042, "armour", bv=.0024, back=.003, rivets=[(s * .058, .058), (s * .078, .044)], rr=.0030, fields=[(rect(min(s * .062, s * .074), .060, max(s * .062, s * .074), .066), -.003, "gun")])
            rel(g, top, chamfer([(s * .040, -.030), (s * .078, -.018), (s * .076, -.046), (s * .036, -.060)], .003), .0036, "gun", bv=.0018, back=.003, rivets=[(s * .046, -.043), (s * .070, -.032)], rr=.0036)
            rel(g, top, chamfer([(s * .030, -.104), (s * .070, -.090), (s * .066, -.158), (s * .022, -.176)], .005), .0050, "armour", bv=.0030, back=.003, grooves=[[(s * .030, -.130), (s * .068, -.118)]], rivets=[(s * .036, -.158), (s * .058, -.104)], rr=.0032)
        rel(g, top, chamfer([(-.024, -.140), (.024, -.140), (.030, -.184), (0, -.200), (-.030, -.184)], .004), .0058, "shell", bv=.0030, back=.003, rivets=[(0, -.180)], rr=.0034)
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
        for y0, up in ((.150, 1), (-.196, -1)) if not FAM.get("plates") else ():  # toothed gold bands at the knee and the ankle
            xs = np.linspace(-h * 1.10, h * 1.10, 5)
            top_ = [(x, y0 + up * (.030 if up > 0 else .010) * (1 if abs(x) > .02 else .2)) for x in np.linspace(-h * 1.10, h * 1.10, 9)]
            low_ = []
            for i in range(28, -1, -1):
                x = -h * 1.10 + 2.2 * h * i / 28
                tooth = .052 if i == 14 else .022 if i % 7 in (4, 5) and 3 < i < 26 else 0
                low_.append((x, y0 - up * (.020 + tooth)))
            rel(g, bow(key, lambda x, y: .010), Polygon(top_ + low_).buffer(0), .008, "brass", bv=.0028, rivets=[(x, y0) for x in np.linspace(-h, h, 9)], rr=.0042, rmat="brass", back=.010)
        rel(g, G.map(180, .20), chamfer([(-h * .85, .16), (-h * .9, -.205), (h * .9, -.205), (h * .85, .16)], .018), .012, "armour", back=.014, rivets=.10, two=True, fields=[(rect(-.045, .02 + .022 * i, .045, .032 + .022 * i), -.007, "gun") for i in range(4)])
    if FAM.get("plates"):  # instead of the gold bands: a stepped collar, a badge, side vents
        rel(g, bow(key, lambda x, y: .010), chamfer([(-h * 1.08, .172), (-h * 1.08, .085), (-h * .55, .050), (h * .55, .050), (h * 1.08, .085), (h * 1.08, .172), (h * .5, .190), (-h * .5, .190)], .010), .010, "armour", bv=.0042, back=.012, two=True, rivets=[(sg * x, y) for sg in (-1, 1) for x, y in ((h * .95, .110), (h * .45, .070), (h * .45, .170))], rr=.005)
        rel(g, bow(key, lambda x, y: .0), chamfer([(-h * 1.08, -.200), (-h * .6, -.160), (h * .6, -.160), (h * 1.08, -.200), (h * 1.08, -.225), (h * .5, -.238), (-h * .5, -.238), (-h * 1.08, -.225)], .008), .020, "armour", bv=.0042, back=.012, two=True)
        emb(g, key, 0, .005, [Polygon([(-.026, .018), (.026, .018), (.010, -.022), (-.010, -.022)])], .013, .004, "brass")
    M.like("GreaveR", "GreaveL", MIRROR, (Kn[0], -Kn[1], Kn[2]), bone="calf_r")
    boots(M, An, cat)


def boots(M, An, cat):
    b = M.part("BootL", tuple(An), bone="foot_l")
    y0 = .197
    lo = -.055 if cat else -.022
    k = 1.30 if cat else 1.0
    kw = 1.95 if cat else 1.0  # how wide
    def plan(g):  # the sole seen from above: x along the foot, y out
        return [(-.105 * k - g, -.036 * kw - g * .6), (-.085 * k, -.046 * kw - g), (.02, -.043 * kw - g), (.12, -.052 * kw - g), (.215, -.047 * kw - g), (.270 * (1.06 if cat else 1) + g, -.022 * kw), (.272 * (1.06 if cat else 1) + g, .020 * kw), (.205, .052 * kw + g), (.11, .057 * kw + g),
                (.01, .046 * kw + g), (-.085 * k, .046 * kw + g), (-.105 * k - g, .036 * kw + g * .6)]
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
    F = [(zt - .004, .275 * (1.05 if cat else 1), -.108 * k, .056 * kw), (zt + .022, .268 * (1.05 if cat else 1), -.106 * k, .055 * kw), (zt + .045, .225, -.100 * k, .052 * kw), (zt + .066, .150, -.092 * k, .048 * kw), (zt + .095, .085, -.085 * k, .046 * kw), (zt + .125, .070 * k, -.080 * k, .046 * kw)]
    S_ = Shell([(z_, (a + c) / 2, y0, (a - c) / 2, w_, 3.2) for z_, a, c, w_ in F], smooth=.6)
    sheet(b, lambda u, v: S_.at(360 * u, lerp(F[0][0], F[-1][0], v)), 56, 16, .004, "polymer" if not cat else "armour", closed=True, edge=0, bead=0, edgemat="polymer")
    # toe cap
    if cat:
        e = ell((.165, y0, zt - .012), (.142, .122, .096), (.72, 0, .69), (-.69, 0, .72))
        rel(b, e, chamfer([(-.112, -.062), (-.130, .010), (-.104, .072), (.104, .072), (.130, .010), (.112, -.062)], .02), .010, "armour", bv=.0045, back=.020, two=True, rivets=[(-.085, .052), (.085, .052)], grooves=[[(-.046, -.06), (-.042, .07)], [(.046, -.06), (.042, .07)]])
        # a steel bumper round the toe, a ridge up the middle
        rel(b, e, chamfer([(-.120, -.066), (-.128, -.020), (-.050, -.010), (-.036, .024), (.036, .024), (.050, -.010), (.128, -.020), (.120, -.066)], .008), .017, "gun", bv=.004, back=.020, two=True, rivets=[(-.095, -.040), (.095, -.040), (0, .008)], rr=.005)
    else:
        e = ell((.185, y0, zt - .016), (.098, .062, .068), (.70, 0, .71), (-.71, 0, .70))
        rel(b, e, Polygon(chamfer([(-.066, -.048), (-.070, .010), (-.050, .050), (.050, .050), (.070, .010), (.066, -.048)], .02)), .005, "polymer", bv=.0025, back=.012, two=True, rivets=[(x, .040) for x in (-.035, 0, .035)], rr=.003)
        for z_ in range(4):
            b.add(taper([(.085 + .020 * z_, y0 - .030, zt + .090 - .016 * z_), (.095 + .020 * z_, y0, zt + .098 - .016 * z_), (.085 + .020 * z_, y0 + .030, zt + .090 - .016 * z_)], .0035, .0035, 6), None, "carbon")
    # instep plates
    n = 4 if cat else 3
    kb = 1.62 if cat else 1.0
    for i in range(n):
        x, z_ = (.135 - .042 * i, zt + .068 + .028 * i) if cat else (.150 - .038 * i, zt + .062 + .030 * i)
        e = ell((x - .050 * k, y0, z_ - .062 * k), (.112 * k, .080 * (k if not cat else 1.62), .108 * k), (.62, 0, .78), (-.78, 0, .62))
        rel(b, e, chamfer([(-.084 * kb, -.030), (-.074 * kb, .030), (.074 * kb, .030), (.084 * kb, -.030), (.03, -.038), (-.03, -.038)], .009), .007 + .001 * i, "armour", bv=.0035, back=.012, two=True, rivets=[(-.062 * kb, 0), (.062 * kb, 0)])
    # heel guard and ankle discs
    rel(b, S_.map(180, zt + .055), chamfer([(-.080 * k, -.040), (-.070 * k, .048), (.070 * k, .048), (.080 * k, -.040)], .012), .008, "armour" if cat else "frame", back=.008, rivets=.06)
    for s in (-1, 1):
        hub(b, T(An[0] - .012, An[1] + s * (.112 if cat else .056), An[2] + .022 + (.012 if cat else 0)) @ AX["y" if s > 0 else "-y"], .050 if cat else .030, .016)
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
        # the face: one plate drawn out into a muzzle, sockets sunk under an angry brow
        keel = KIND in ("Blade", "Breacher")
        def out_(x, y):
            down = np.clip((.016 - y) / .062, 0, 1)
            if keel:  # a closed face drawn to an edge like a prow
                return .050 * down * np.clip(1 - np.abs(x) / .064, 0, 1) ** .85
            return .044 * down * np.clip((.064 - np.abs(x)) / .036, 0, 1) ** .9
        F0 = bow(J.map(0, -.030), out_)
        ol = [(0, .050), (.104, .050), (.114, .004), (.104, -.030), (.070, -.050), (.044, -.090), (.020, -.096), (0, -.096)]
        sock = [(.012, .002), (.046, -.009), (.084, -.001), (.094, .026), (.050, .022), (.014, .012)]
        fl = [(Polygon(sock).buffer(.004), .0025, None, .002), (Polygon([(-x, y) for x, y in sock]).buffer(.004), .0025, None, .002), (sock, -.007, "glass", .002), ([(-x, y) for x, y in sock], -.007, "glass", .002)]
        gr_ = Polygon([(-.013, -.014), (.013, -.014), (.027, -.084), (-.027, -.084)])
        if keel:
            n_ = 4 if KIND == "Blade" else 3
            fl += [(aff.translate(aff.rotate(rect(-.0036, -.019 + .003 * q, .0036, .019 - .003 * q), sg * 20), sg * (.016 + .0125 * q), -.052 + .006 * q), -.010, "gun", .0012) for sg in (-1, 1) for q in range(n_)]
        else:
            fl += [(gr_.buffer(.0065, join_style=2), .0040, None, .002), (gr_, -.015, "gun", .0015)]
            fl += [(aff.translate(aff.rotate(rect(-.0034, -.013, .0034, .013), sg * 24), sg * (.043 + .011 * q), -.046 + .004 * q), -.007, "gun", .0012) for sg in (-1, 1) for q in range(2 if KIND == "Rifle" else 0)]
        rel(h, F0, chamfer(mirror(ol[::-1]), .006), .008, "armour", bv=.0035, back=.016, step=.007, fields=fl, rivets=[(sg * x, y) for sg in (-1, 1) for x, y in ((.098, -.018), (.062, -.044))], rr=.0032)
        for sg in (-1, 1):
            rel(h, F0, [(sg * x, y) for x, y in ((.018, .003), (.046, -.004), (.080, .003), (.087, .019), (.050, .015), (.020, .009))][::sg], .0042, "glow", bv=.0012, grit=0, back=.002)
        if not keel:
            for q in range(6):  # ribbed throat of the breather
                t = (q - 2.5) / 2.5
                pts = []
                for y in np.linspace(-.016, -.082, 7):
                    hw = .0115 + (-.014 - y) / .070 * .0135
                    pts.append(tuple(F0(np.array(t * hw), np.array(y)) + normal(F0, np.array(t * hw), np.array(y)) * -.0015))
                h.tube(pts, .0038, "rubber", 8, ribs=.006)
            m = on(F0, 0, -.086, .004)
            h.add(lathe([(.012, -.012), (.0175, -.010), (.0190, -.004), (.0190, .003), (.0165, .006), (.0140, .003), (.0120, .003), (.0105, .006), (.0085, .003), (.0065, .003), (.005, .006), (0, .006)], 32), m, "steel")
        # the brow: the skull's own edge, thick, dropping to the nose
        brow = [(0, -.040), (.012, -.038), (.052, -.023), (.096, -.014), (.124, -.018), (.134, .020), (.104, .052), (0, .058)]
        rel(h, J.map(0, .030, .004), chamfer(mirror(brow), .005), .0125, "armour", bv=.0045, back=.014, rivets=[(sg * .088, .016) for sg in (-1, 1)], rr=.0048, grooves=[[(.030, -.02), (.026, .058)], [(-.030, -.02), (-.026, .058)]])
        # a ridge over the skull, ending in a lamp housing
        rel(h, up, [(-.030, .118), (.030, .118), (.027, -.02), (.020, -.17), (-.020, -.17), (-.027, -.02)], .019, "shell" if KIND in ("Captain", "Breacher") else "armour", bv=.0045, back=.006, rivets=[(sg * .018, y) for sg in (-1, 1) for y in (.0, -.09)], fields=[(rect(-.019, .104, .019, .1185), -.013, "gun", .001)])
        if KIND in ("Captain", "Breacher"):  # a red stripe over the skull
            rel(h, up, [(-.036, .118), (.036, .118), (.040, -.02), (.032, -.165), (-.032, -.165), (-.040, -.02)], .0105, "shell", bv=.002, back=.004)
        if KIND in ("Blade", "Captain"):  # the star on the brow
            insignia(h, J.map(0, .064, .004), 0, .0, .012, .0125, .003, stand_in=orbit(.012, False), step=.004)
        if KIND in ("", "Captain"):
            # lens cluster over the right eye
            m = front(.158, .000, -.050, -16)
            slab(h, m, chamfer([(-.044, -.030), (.022, -.030), (.030, -.010), (.030, .024), (-.036, .036), (-.048, .020)], .006), .018, "gun", bv=.0035, back=.030, rivets=[(-.038, .024), (.018, -.022), (-.036, -.022)], grooves=[[(-.010, -.03), (-.010, .034)]])
            lens(h, m @ T(.009, .002, .018), .0185, "glow", "steel", .018)
            lens(h, m @ T(-.026, .016, .016), .0085, "glow", "steel", .012)
            lens(h, m @ T(-.022, -.014, .016), .0085, "glow", "steel", .012)
            if KIND:  # a fourth eye above
                lens(h, m @ T(.012, .030, .012), .0090, "glow", "steel", .018)
        elif KIND == "Rifle":  # one big aiming eye
            m = front(.146, .010, -.044, -18)
            slab(h, m, chamfer([(-.024, -.022), (.024, -.022), (.026, .018), (-.020, .024)], .006), .012, "gun", bv=.003, back=.016, rivets=[(-.018, .016), (.018, -.016)])
            lens(h, m @ T(.002, .000, .012), .0195, "glow", "steel", .022)
        if KIND == "":
            for s in (-1, 1):  # lamps at the temples
                mm = front(.092, .076, s * .100, 0)
                h.add(cyl(.0225, .050, .003, 30), mm @ T(0, 0, -.022), "armour")
                h.add(lathe([(.0225, -.008), (.0255, -.006), (.0255, .004), (.0225, .006)], 30), mm, "gun")
                h.add(box((.012, .034, .024), .003, 2), T(.066, s * .088, cz + .066), "steel")
                lens(h, mm @ T(0, 0, .002), .0158, "glow", "steel", .008)
        else:  # sensor box at the right temple, aerials
            h.add(box((.044, .022, .034), .004, 2), T(.052, -.103, cz + .050), "gun")
            lens(h, front(.076, .052, -.104), .0085, "glow", "steel", .007)
            for s in {"Rifle": (-1,), "Captain": (-1, 1)}.get(KIND, ()):
                h.add(cyl(.0055, .040, .001, 14), T(.030, s * .108, cz + .056), "steel")
                h.add(taper([(.030, s * .108, cz + .050), (.024, s * .112, cz + .205)], .0026, .0016, 8), None, "gun")
                h.add(ball(.0034, 8), T(.024, s * .112, cz + .207), "steel")
        for s in (-1, 1):
            d = Side(h, s)
            mc = fr(.120, .074, cz - .092, 42, -12)
            d.add(lathe([(0, -.024), (.023, -.024), (.0265, -.018), (.0265, .010), (.0290, .012), (.0290, .018), (.0245, .022), (.019, .022), (.017, .014), (0, .014)], 32), mc, "armour")
            d.add(lathe([(.0180, .0225), (.0150, .024), (.0150, .015), (0, .015)], 28), mc, "steel")
            for i in range(3):
                d.add(box((.024, .003, .004), .0006, 1), mc @ T(0, -.007 + .007 * i, .013), "gun")
            hose(d, [(.112, .078, cz - .102), (.085, .100, cz - .112), (.040, .108, cz - .096), (.012, .102, cz - .062)], .0125, "rubber", .009)
        return
    # ---- the guard ----
    rel(h, J.map(0, .040, .004), chamfer([(-.150, -.034), (-.140, .014), (-.060, .020), (-.030, .044), (.030, .044), (.060, .020), (.140, .014), (.150, -.034), (.105, -.012), (.045, -.006), (.012, -.020), (-.012, -.020), (-.045, -.006), (-.105, -.012)], .005), .010, "brass", bv=.0035, back=.012, trim=.006, triml=.002,
        rivets=[(s * x, .014) for s in (-1, 1) for x in (.06, .095, .128)], rr=.0036)
    m = front(.170, .062, pitch=14)
    # the gold runs from the brow up over the skull to the crest's foot, a tall plaque on it
    rel(h, up, [(-.062, .196), (.062, .196), (.050, .150), (.030, .115), (.026, .040), (-.026, .040), (-.030, .115), (-.050, .150)], .0105, "brass", bv=.0035, back=.006, rivets=[(sg * x, y) for sg in (-1, 1) for x, y in ((.046, .172), (.022, .110), (.018, .055))], rr=.0042)
    slab(h, m, chamfer([(-.020, -.044), (.020, -.044), (.025, .010), (.017, .050), (-.017, .050), (-.025, .010)], .005), .013, "brass", bv=.003, trim=.0045, triml=.0028, back=.016)
    insignia(h, plane(m), 0, .016, .014, .013, .0035, stand_in=orbit(.014, False))
    h.add(lathe([(.012, -.002), (.0135, .002), (.0125, .006), (.010, .006), (.0085, .010), (0, .012)], 24), m @ T(0, -.022, .013), "brass")
    # its peak, and a strap down each cheek to a big ear disc
    rel(h, J.map(0, .016, .012), [(-.128, .006), (-.128, -.010), (-.080, -.006), (-.040, .000), (0, -.012), (.040, .000), (.080, -.006), (.128, -.010), (.128, .006)], .012, "brass", bv=.0035, back=.010, rivets=0)
    for s in (-1, 1):
        d = Side(h, s)
        rel(d, J.map(82, .018, .007), chamfer([(-.034, .044), (-.030, -.050), (-.008, -.062), (.022, -.050), (.040, .044)], .008), .008, "brass", bv=.003, back=.012, rivets=[(-.014, .028), (.018, .028), (-.010, -.040)], rr=.004)
        em = T(cx - .034, .112, cz - .024) @ AX["y"]
        d.add(lathe([(.050, -.03), (.053, -.004), (.050, .010), (.042, .012), (.040, .006), (.030, .006), (.027, .018), (.010, .020), (0, .020)], 44), em, "steel")
        d.add(box((.044, .007, .005), .001, 1), em @ T(0, 0, .020), "gun")
        for i in range(8):
            d.add(cyl(.0032, .004, .0005, 8), em @ T(.036 * math.cos(i * .785), .036 * math.sin(i * .785), .007), "gun")
    # goggles
    rel(h, J.map(0, -.002, .000), chamfer([(-.120, -.026), (.120, -.026), (.120, .022), (-.120, .022)], .006), .010, "gun", bv=.003, back=.006, rivets=[(-.10, .010), (-.10, -.014), (.10, .010), (.10, -.014)], grit=.5)
    m = front(.158, -.003, -.034, -14)
    lens(h, m, .0225, "lamp", "steel", .020)
    for x, y in ((-.034, .012), (-.034, -.011)):
        lens(h, m @ T(x, y, -.010), .0062, "lamp", "steel", .010)
    f = J.map(0, -.002, .010)
    rel(h, f, chamfer([(.018, -.018), (.092, -.018), (.096, .014), (.020, .012)], .005), .004, "steel", bv=.0015, grit=0, fields=[(chamfer([(.024, -.013), (.086, -.013), (.089, .009), (.026, .007)], .004), -.002, "glass", .001)])
    for i in range(3):
        rel(h, f, [(.030, .002 - .006 * i), (.030 + .020 - .004 * i, .002 - .006 * i), (.050 - .004 * i, .0038 - .006 * i), (.030, .0038 - .006 * i)], .0032, "lamp", bv=.0004, grit=0)
    lower_face(h, J, cx, cz, "armour", True)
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
    A0, A1 = 44, 196  # degrees round the skull, 0 = front, 90 = top
    ctr = np.array([cx, 0, cz])
    pos = lambda a, r_: ctr + np.array([math.cos(math.radians(a)) * (R0[0] + r_), 0, math.sin(math.radians(a)) * (R0[2] + r_)])
    def arch(r0, r1, a0, a1, w_, mat, bv=.003):
        P = [pos(a, r1) for a in np.linspace(a0, a1, 26)] + [pos(a, r0) for a in np.linspace(a1, a0, 26)]
        c.add(prism([(p[0], p[2]) for p in P], w_, bv, 2), None, mat)
    arch(.052, .078, 48, 186, .046, "brass", .005)
    arch(.046, .054, 50, 186, .036, "brass")
    arch(.004, .018, 48, 180, .030, "brass")
    for a in np.linspace(58, 176, 13):
        p, q_ = pos(a, .010), pos(a, .050)
        c.add(taper([tuple(p), tuple(q_)], .0085, .0085, 10), None, "brass")
    arch(.002, .046, 62, 176, .008, "gun")
    p = pos(47, .064)
    c.add(box((.042, .066, .034), .005, 2), T(*p) @ R("y", -43), "brass")
    c.add(box((.032, .052, .006), .002, 1), T(*pos(46, .083)) @ R("y", -43), "brass")
    c.add(prism([(q_[0], q_[2]) for q_ in (pos(36, .004), pos(40, .050), pos(54, .056), pos(56, .004))], .030, .004, 2), None, "brass")
    for s in (-1, 1):
        for a in np.linspace(52, 168, 9):
            q_ = pos(a, .065)
            c.add(ball(.0058, 9, .6), T(q_[0], s * .023, q_[2]) @ AX["y" if s > 0 else "-y"], "brass")
    rg = np.random.default_rng(5)
    for i in range(3400):
        a = rg.uniform(A0 + 6, A1 - 8)
        y = rg.uniform(-.021, .021)
        L = (.112 + .012 * math.sin(math.radians(min(180, a)))) * rg.uniform(.86, 1.06)
        band = int((a - A0) / 21) % 2
        lean = math.radians(a + rg.normal(0, 4) + (12 if a > 150 else 0))
        p0 = pos(min(a, 186), .074)
        d_ = np.array([math.cos(lean), y * 9 + rg.normal(0, .05), math.sin(lean)])
        sag = max(0, (a - 120) / 85) ** 1.5
        P = [p0 + np.array([0, y, 0]) + d_ * L * t * (1 + .55 * sag) + np.array([-.02 * sag * t * t, 0, -.10 * sag * t * t]) for t in (0, .35, .7, 1)]
        if a >= 176 or sag > .3:
            P[-1] = P[-1] + np.array([0, rg.normal(0, .006), 0])
        c.add(taper([tuple(q_) for q_ in P], .0023, .0007, 3), None, "soot" if band else "fabric")


def lower_face(h, J, cx, cz, ms, cans):
    """The breather below the eyes."""
    # the lower face: a wedge drawn out, a grille, cans with or without hoses
    out_ = lambda x, y: .042 * np.clip((.022 - y) / .066, 0, 1) * np.clip((.064 - np.abs(x)) / .036, 0, 1) ** .9
    F0 = bow(J.map(0, -.030), out_)
    grille = Polygon([(-.012, -.026), (.012, -.026), (.020, -.080), (-.020, -.080)])
    rel(h, F0, chamfer(mirror([(0, .012), (.014, .010), (.034, -.006), (.050, -.008), (.106, -.004), (.108, -.030), (.074, -.052), (.046, -.090), (.018, -.097), (0, -.097)]), .006), .008, ms, bv=.0035, back=.016, step=.007,
        fields=[(grille.buffer(.0055, join_style=2), .0035, None, .002), (grille, -.010, "gun", .0015)] + [(aff.translate(aff.rotate(rect(-.0030, -.012, .0030, .012), sg * 24), sg * (.044 + .011 * q_), -.050 + .005 * q_), -.006, "gun", .0012) for sg in (-1, 1) for q_ in range(3)], rivets=[(sg * .094, -.018) for sg in (-1, 1)], rr=.0034, grooves=[[(sg * .030, -.016), (sg * .034, -.092)] for sg in (-1, 1)])
    for i in range(6):
        y = -.032 - .0088 * i
        q_ = on(F0, 0, y, -.002)
        h.add(box((.022 + .0022 * i, .0042, .008), .001, 1), q_, "steel")
    for s in (-1, 1):
        d = Side(h, s)
        mc = fr(.122, .072, cz - .092, 42, -12)
        d.add(lathe([(0, -.024), (.022, -.024), (.0255, -.018), (.0255, .008), (.0280, .010), (.0280, .016), (.0235, .021), (.018, .021), (.016, .013), (0, .013)], 32), mc, "steel" if ms != "armour" else "armour")
        for i in range(4):
            d.add(box((.026, .003, .004), .0006, 1), mc @ T(0, -.0095 + .0063 * i, .015), "gun")
        if cans:
            hose(d, [(.112, .080, cz - .104), (.082, .104, cz - .114), (.040, .112, cz - .096), (.012, .106, cz - .058)], .0130, "rubber", .009)
        else:
            d.add(loft([(-.020, .012, -.015, .015, 4), (.055, .014, -.018, .018, 4)], 20, 4, sub=2), T(.060, .092, cz - .078) @ R("z", -14), "gun")


def family_helmet(M, cat):
    """The janissaries' plain fighting helmet: ribbed skull, a lamp on the brow, goggles or a steel plate over the eyes, a breather."""
    h = M.part("Helmet", (.045, 0, 1.64), bone="head")
    cx, cz = .042, 1.660
    up = ell((cx, 0, cz), (.128, .100, .122), (0, 0, 1), (1, 0, 0))
    q = math.pi / 2 * up.k
    ring_ = lambda r, a0, a1, n=30: [(r * math.sin(math.radians(a)), r * math.cos(math.radians(a))) for a in np.linspace(a0, a1, n)]
    dome = Polygon(ring_(q * .84, -62, 62, 20) + ring_(q * 1.18, 68, 292, 44))
    seams = [[(s * .030, .16), (s * .034, 0), (s * .030, -.19)] for s in (-1, 1)] + [[(s * .19, -.010), (s * .034, .004)] for s in (-1, 1)] + [[(s * .15, -.115), (s * .034, -.080)] for s in (-1, 1)]
    rel(h, up, dome, .007, "armour", bv=.004, grooves=seams, gw=.0026, gd=.0022, back=.012, two=True, step=.010, rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.052, .10), (.10, .03), (.12, -.05), (.06, -.13))], rr=.0036)
    J = Shell([(-.125, .046, 0, .076, .062, 2.3), (-.080, .052, 0, .098, .077, 2.3), (-.030, .050, 0, .116, .092, 2.3), (.030, .042, 0, .122, .096, 2.2), (.060, .042, 0, .120, .094, 2.2)], np.array(T(0, 0, cz)))
    J.tube(h, -.120, .058, "gun", -.008, 52, 6)
    front = lambda x, z_, y=0.0, yaw=0, pitch=0, roll=0: fr(x, y, cz + z_, yaw, pitch, roll)
    ms = FAM["mask"]
    for s in (-1, 1):
        d = Side(h, s)
        rel(d, J.map(74, -.045), chamfer([(-.052, .060), (-.060, -.030), (-.020, -.072), (.056, -.060), (.066, .062)], .010), .008, "armour", bv=.0035, back=.010, rivets=[(.050, -.045), (.052, .040)], grooves=[[(-.052, .012), (.01, .004), (.02, -.072)]])
        rel(d, J.map(136, -.030), chamfer([(-.052, .070), (-.050, -.058), (.074, -.068), (.074, .070)], .008), .008, "armour", bv=.0035, back=.010, rivets=[(.02, -.05), (-.035, -.045)], fields=[(rect(-.026, -.030 + .015 * i, .030, -.022 + .015 * i), -.005, "gun") for i in range(3)])
        em = T(cx - .012, .104, cz - .020) @ AX["y"]
        d.add(lathe([(.042, -.02), (.045, -.002), (.042, .010), (.035, .012), (.033, .005), (.022, .005), (.020, .015), (0, .016)], 40), em, "steel")
        d.add(box((.034, .006, .004), .001, 1), em @ T(0, 0, .016) @ R("z", 30), "gun")
    # skull rib, its hood open to the front
    rib = "steel" if FAM["steel"] else "shell"
    if FAM["stripe"]:
        side_ = [(-.052, .150), (.052, .150), (.050, -.02), (.040, -.175), (-.040, -.175), (-.050, -.02)] if cat else [(.034, .150), (.120, .080), (.150, -.02), (.110, -.15), (.034, -.175)]
        rel(h, up, side_, .0085, "shell", bv=.002, back=.004)
    rel(h, up, [(-.030, .124), (.030, .124), (.027, -.02), (.020, -.17), (-.020, -.17), (-.027, -.02)], .018, rib if cat or FAM["steel"] and SUIT != "Trooper" else "armour", bv=.0045, back=.006, rivets=[(sg * .018, y) for sg in (-1, 1) for y in (.0, -.09)], fields=[(rect(-.019, .110, .019, .1245), -.012, "gun", .001)])
    # brow, with the lamp box on it
    brow = [(0, -.016), (.040, -.018), (.084, -.010), (.124, -.018), (.134, .020), (.104, .052), (0, .058)]
    rel(h, J.map(0, .030, .004), chamfer(mirror(brow), .005), .0115, "armour", bv=.0045, back=.014, rivets=[(sg * .098, .014) for sg in (-1, 1)], rr=.0046, grooves=[[(sg * .040, -.02), (sg * .034, .058)] for sg in (-1, 1)])
    m = front(.172, .054, pitch=14)
    slab(h, m, chamfer([(-.022, -.028), (.022, -.028), (.026, .008), (.018, .032), (-.018, .032), (-.026, .008)], .005), .013, "steel", bv=.003, back=.014, rivets=[(sg * .017, .020) for sg in (-1, 1)], rr=.003, fields=[(chamfer([(-.011, -.019), (.011, -.019), (.011, .012), (-.011, .012)], .003), -.005, "glass", .002)])
    slab(h, m @ T(0, -.003, .007), rect(-.0075, -.011, .0075, .011), .004, "glow", bv=.001, grit=0, back=.002)
    # eyes
    if FAM["head"] == "goggles":
        gog = chamfer(mirror([(0, -.012), (.016, -.014), (.030, -.030), (.086, -.030), (.112, -.016), (.114, .016), (.060, .020), (0, .014)]), .005)
        rel(h, J.map(0, -.006, .001), gog, .011, "gun", bv=.0035, back=.010, step=.008, rivets=[(sg * .104, -.004) for sg in (-1, 1)], rr=.0032,
            fields=[(chamfer(mirror([(0, -.004), (.018, -.006), (.034, -.022), (.082, -.022), (.098, -.012), (.099, .010), (.056, .013), (0, .007)]), .004), -.005, "glass", .003)])
    else:
        pl = chamfer(mirror([(0, -.040), (.050, -.036), (.090, -.026), (.140, -.026), (.146, .022), (.110, .030), (0, .030)]), .008)
        rel(h, J.map(0, -.002, .010), pl, .012, "steel", bv=.0055, back=.020, two=True, rivets=[(sg * x, y) for sg in (-1, 1) for x, y in ((.126, .008), (.126, -.014), (.070, .020))], rr=.0042, gw=.0028, gd=.0026, grooves=[[(-.146, .000), (-.060, -.002), (-.030, -.040)], [(.146, .000), (.060, -.002), (.030, -.040)]],
            fields=[(chamfer([(-.052, -.006), (.052, -.006), (.050, .004), (-.050, .004)], .002), -.007, "glass", .002)])
        for x_, z_, r_ in ((.050, .010, .0085), (.058, -.016, .0062), (.074, -.010, .0062)):
            q_ = on(J.map(0, -.002, .022), -x_ if False else x_, z_, .0)
            lens(h, q_, r_, "glow" if r_ > .008 else "glass", "gun", .009)
    lower_face(h, J, cx, cz, ms, FAM["cans"])
    # lamps, sensor box, aerial
    s = -1 if SUIT in ("Breaker", "Trooper") else 1
    d = Side(h, s)
    d.add(cyl(.0200, .048, .003, 30), front(.066, .062, .102), "gun")
    lens(d, front(.090, .062, .102), .0135, "glow", "steel", .010)
    d.add(box((.026, .020, .020), .004, 2), T(.056, .092, cz + .056), "steel")
    d = Side(h, -s)
    d.add(box((.048, .022, .036), .005, 2), T(.036, .110, cz + .040), "gun")
    d.add(box((.018, .004, .012), .001, 1), T(.044, .122, cz + .042), "glow")
    if not cat:
        d.add(cyl(.0052, .036, .001, 14), T(.022, .114, cz + .072), "steel")
        d.add(taper([(.022, .114, cz + .080), (.016, .118, cz + .215)], .0026, .0016, 8), None, "gun")


def cloth(M, cat):
    """Heavy worn cloth: a tabard before, two skirts at the sides and one behind, gold borders, torn hems."""
    k = 1.30 if cat else 1.0
    D = .56 if not cat else .57
    zt = .985
    W = Shell(shape([(zt - D - .04, .02, 0, .250, .285 if not cat else .330, 2.3), (zt - D * .5, .016, 0, .200, .235 if not cat else .280, 2.4), (zt, .014, 0, .150, .176, 2.5)], s=(k, k * .97)), smooth=1.5)
    rg = np.random.default_rng(3)
    def panel(name, a0, w_, L, off, seed, torn=1.0, amp=.010, badge=None, flare=1.25, fringe=False, mat="fabric", tr=.012):
        if FAM and name not in FAM["cloth"]:
            return
        if FAM.get("rag") and name == "Tabard":
            mat, badge, fringe, torn = "soot", None, False, 1.6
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
        panel("Tabard", 0, .180, D + .085, .034, 1.0, .55, .009, lambda p, f: lozenges(p, f, -D + .015, .036), 1.12)
        for s, n in ((1, "SkirtL"), (-1, "SkirtR")):
            panel(n, s * 100, .260, D + .12, .004, 2.0 + s, .7, .015, lambda p, f: lozenges(p, f, -D - .035, .050), 1.42, tr=.015)
        panel("SkirtBack", 180, .290, D + .08, .004, 5.0, 1.1, .014, None, 1.35, tr=.015)
    else:
        def guardmark(p, f):
            insignia(p, f, 0, -.290, .027, .0022, .0014, kind="cloth", mat="mesh", stand_in=orbit(.027), step=.008)
        panel("Tabard", -3, .150, D - .105, .020, 1.0, 1.0, .007, lambda p, f: scrolls(p, f, -D + .14, .05), 1.12, fringe=True)
        panel("Stole", 36, .078, D - .21, .032, 3.0, .2, .004, guardmark, 1.02, fringe=True, tr=.007)
        for s, n in ((1, "SkirtL"), (-1, "SkirtR")):
            panel(n, s * 80, .240, D + .035, .030, 2.0 + s, 1.0, .012, lambda p, f: scrolls(p, f, -D + .04, .05), 1.45, tr=.013)
        panel("SkirtBack", 180, .230, D + .06, .020, 5.0, 1.2, .013, None, 1.35, tr=.013)
