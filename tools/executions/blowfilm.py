"""The killer's blow over someone on the ground, on dressed bodies, as the game plays that clip (melee/stage.py: blends, planted feet):
blender -b -P blowfilm.py -- OUT --victim out|crawl|held [--turn DEG: the body from the neck, right of the way the killer faces] [--at 0.9,1.0 | --range -0.5,2.0 --fps 30] [--cam yaw,up,metres,lens]
The killer stands where blow.py says the recorded blow lands on the neck; nothing is bent to make it fit. What the game's physics and gore
do to the one on the ground once the blade lands isn't here, and isn't pretended. Scanned textures from EXECUTION_TEX."""
import argparse, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blow import *
import bodies, rend as R, bpy
from mathutils import Matrix, Vector

TEX = os.environ.get("EXECUTION_TEX", "/root/work/tex")
P = argparse.ArgumentParser(); P.add_argument("out"); P.add_argument("--victim", default="out"); P.add_argument("--scene", help="front|side|back|crawl: the whole long spear execution (scene.py), --victim and --clip aside"); P.add_argument("--who", default="smith,drifter"); P.add_argument("--turn", type=float, default=-130.); P.add_argument("--clip", default="Motion_TwoHand_ComboA1"); P.add_argument("--reach", type=float, default=.78)
P.add_argument("--at"); P.add_argument("--range", default="-0.5,2.0"); P.add_argument("--fps", type=int, default=30); P.add_argument("--size", default="960x540"); P.add_argument("--samples", type=int, default=6); P.add_argument("--cam", default="-60,12,4.6,40"); P.add_argument("--end", type=float); P.add_argument("--linger", type=float, default=.45); P.add_argument("--part", default="0/1"); P.add_argument("--close", action="store_true", help="the camera looks at the one on the ground"); P.add_argument("--clear", action="store_true", help="no pictures: how near spear, legs and arms come to the other body")
a = P.parse_args(sys.argv[sys.argv.index("--") + 1:]); W, H = map(int, a.size.split("x")); os.makedirs(a.out, exist_ok=True)


def scan(name, scale=1., tint=None, bump=1., metal=0., rough=None, coords="Object"):
    """A scanned material (Poly Haven) laid on by position, with its grain."""
    m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); c = n.nodes.new("ShaderNodeTexCoord"); mp = n.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (scale,) * 3; n.links.new(c.outputs[coords], mp.inputs[0])
    def t(k, cs):
        f = f"{TEX}/{name}_{k}_1k.jpg"
        if not os.path.exists(f): return None
        x = n.nodes.new("ShaderNodeTexImage"); x.image = R.img(f, cs); x.projection = "BOX"; x.projection_blend = .2; n.links.new(mp.outputs[0], x.inputs[0]); return x
    d, r, h = t("diff", "sRGB"), t("rough", "Non-Color"), t("nor_gl", "Non-Color")
    if d:
        out = d.outputs[0]
        if tint: x = n.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"; x.blend_type = "MULTIPLY"; x.inputs[0].default_value = 1; x.inputs[7].default_value = (*tint, 1); n.links.new(out, x.inputs[6]); out = x.outputs[2]
        n.links.new(out, b.inputs["Base Color"])
    elif tint: b.inputs["Base Color"].default_value = (*tint, 1)
    if r and rough is None: n.links.new(r.outputs[0], b.inputs["Roughness"])
    elif rough is not None: b.inputs["Roughness"].default_value = rough
    if h and coords == "UV": x = n.nodes.new("ShaderNodeNormalMap"); x.inputs[0].default_value = bump; n.links.new(h.outputs[0], x.inputs[1]); n.links.new(x.outputs[0], b.inputs["Normal"])
    elif d: x = n.nodes.new("ShaderNodeBump"); x.inputs["Strength"].default_value = .35 * bump; x.inputs["Distance"].default_value = .01; n.links.new((r or d).outputs[0], x.inputs["Height"]); n.links.new(x.outputs[0], b.inputs["Normal"])
    b.inputs["Metallic"].default_value = metal; return m


R.start(W, H, a.samples); sc = R.sc; sc.render.threads_mode = "FIXED"; sc.render.threads = int(os.environ.get("THREADS", 2))
for o in [o for o in sc.objects if o.type == "LIGHT"]: bpy.data.objects.remove(o)
w = sc.world.node_tree; e = w.nodes.new("ShaderNodeTexEnvironment"); e.image = bpy.data.images.load(TEX + "/sky.hdr"); bg = next(x for x in w.nodes if x.type == "BACKGROUND"); mp = w.nodes.new("ShaderNodeMapping"); mp.inputs["Rotation"].default_value = (0, 0, 2.4); tc = w.nodes.new("ShaderNodeTexCoord")
w.links.new(tc.outputs["Generated"], mp.inputs[0]); w.links.new(mp.outputs[0], e.inputs[0]); w.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .8
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 3.2; sun.data.angle = .03; sun.data.color = (1, .93, .82); sun.rotation_euler = (math.radians(48), 0, math.radians(-35)); sc.collection.objects.link(sun)
# The ground: a hand's breadth of real unevenness far off, flat where they lie.
bpy.ops.mesh.primitive_grid_add(x_subdivisions=160, y_subdivisions=160, size=40); g = bpy.context.object; me = g.data; co = np.zeros(len(me.vertices) * 3, "f4"); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3); far = np.clip((np.hypot(co[:, 0], co[:, 1]) - 2.5) / 4, 0, 1)
co[:, 2] = far * (.09 * np.sin(co[:, 0] * 1.3 + 1) * np.cos(co[:, 1] * 1.1) + .05 * np.sin(co[:, 0] * 3.1) * np.sin(co[:, 1] * 2.7 + 2)); me.vertices.foreach_set("co", co.ravel()); me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); g.data.materials.append(scan("brown_mud_02", .42, bump=1.6))


def wall_at(y, turn=0., long=14., gap=None):
    bpy.ops.mesh.primitive_cube_add(size=1); o = bpy.context.object; o.scale = (long, .3, 3.2); o.rotation_euler = (0, 0, turn); o.location = Matrix.Rotation(turn, 3, "Z") @ Vector((0, y, 1.0)); o.data.materials.append(scan("castle_brick_07", 1.)); bpy.ops.object.transform_apply(scale=True); return o


# Weapons: turned and forged shapes, the grip's middle at 0 and the weapon along +x, the edge towards +y.
MET, WOOD, LEA, DARK = scan("metal_plate", 5, (.80, .80, .82), .5, 1.), scan("dark_wood", 4, None, 1.), scan("brown_leather", 7, (.10, .055, .03), 1.5, 0.), scan("rusty_metal_02", 5, (.30, .30, .32), .6, .9)


def solid(name, rows, mat, sides=4, edge=None):
    """Rows of (along, half width, half thickness[, sideways]); sides 4 is a blade's diamond, more a round bar."""
    v, f = [], []
    for x, wd, th, *s in rows:
        for k in range(sides): q = 2 * math.pi * k / sides; v.append((x, wd * math.cos(q) + (s[0] if s else 0), th * math.sin(q)))
    for i in range(len(rows) - 1):
        for k in range(sides): f.append((sides * i + k, sides * i + (k + 1) % sides, sides * (i + 1) + (k + 1) % sides, sides * (i + 1) + k))
    f += [tuple(range(sides))[::-1], tuple(range(len(v) - sides, len(v)))]; me = bpy.data.meshes.new(name); me.from_pydata(v, [], f); me.materials.append(mat); o = bpy.data.objects.new(name, me); sc.collection.objects.link(o)
    if sides > 4: me.polygons.foreach_set("use_smooth", [len(p.vertices) == 4 for p in me.polygons])
    return o


if a.scene: a.clip, a.victim = "Motion_Exec_SpearHeld", "scene"
SPEAR = a.clip.startswith("Motion_Exec_Spear"); HELDON = a.victim == "held"
[wall_at(*w) for w in ((5.5, .12), (7.5, -1.35))]
L, BUTT = 1.1, .20
if SPEAR:
    arm = [solid("haft", [(-.95, .010, .010), (-.945, .0150, .0150)] + [(-.93 + 1.75 * i / 40, .0150 + .0006 * math.sin(i * 2.1), .0150 + .0006 * math.sin(i * 1.3 + 1)) for i in range(41)], WOOD, 12), solid("binding", [(.70 + .13 * i / 16, .0175 * (1 + .06 * (i % 2)), .0175 * (1 + .06 * (i % 2))) for i in range(17)], LEA, 10),
           solid("socket", [(.80, .0185, .0185), (.86, .016, .014), (.89, .012, .009)], DARK, 12), solid("point", [(.87, .010, .006), (.91, .026, .0055), (.97, .024, .005), (1.05, .013, .0035), (1.1, .0008, .0006)], MET)]
else:
    arm = [solid("grip", [(-BUTT + .03 + (BUTT + .02) * i / 24, .015 * (1 + .07 * (i % 2)), .0128 * (1 + .07 * (i % 2))) for i in range(25)], LEA, 10),
           solid("pommel", [(-BUTT - .01, .006, .006), (-BUTT, .021, .019), (-BUTT + .02, .024, .021), (-BUTT + .035, .015, .013)], DARK, 12), solid("guard", [(.045, .010, .010), (.05, .10, .012), (.066, .10, .012), (.071, .012, .010)], DARK, 8),
           solid("blade", [(.066, .026, .0055), (L * .55, .0234, .005), (L * .86, .0177, .004), (L * .95, .011, .003), (L, .0008, .0006)], MET), solid("fuller", [(.07, .007, .0062), (L * .62, .005, .0052)], DARK)]
K, V = map(Body2, a.who.split(",")); figs = [R.Fig(K.b), __import__("gore").Bleeds(V.b, V.k / Body2("man").k) if a.scene and not a.clear else R.Fig(V.b)]
# How the one on the ground is: out cold, or getting away on hands and knees (a recorded crawl; the game has its own), over the same seconds.
LIES = ("ExecTwoSlashQuickVictim", 0., 0.) if a.victim == "out" else ("cmu_111_03", 5.4, 1.)
lies = lambda t: V.fk(*V.at(LIES[0], LIES[1] + t * LIES[2]))
if HELDON:
    # Crawling away until the foot comes down, then its own part (victim.py), laid over in the time a clip takes to come in.
    from victim import FROM, NAME as PART
    first = I["pelvis"]
    def turned(q, ang): M = quat_mats(q); M[first] = np.array([[math.cos(ang), -math.sin(ang), 0], [math.sin(ang), math.cos(ang), 0], [0, 0, 1]]) @ M[first]; return mats_to_quats(M)
    q1, h1 = V.at(PART, 0.); q0, h0 = V.at("cmu_111_03", 8.0); way = lambda q, h: (lambda X: math.atan2(*(X[I["neck_01"]] - X[I["pelvis"]])[[1, 0]]))(V.fk(q, h)[1]); off = way(q1, h1) - way(q0, h0); c0, s0 = math.cos(off), math.sin(off); RZ = np.array([[c0, -s0, 0], [s0, c0, 0], [0, 0, 1]]); IN_ = .30
    def lies(t):
        q, h = V.at("cmu_111_03", 8.0 + min(t - FROM, IN_)); q = turned(q, off); h = RZ @ (h - h0 * [1, 1, 0]) + h1 * [1, 1, 0] + [0, 0, .035]
        if t <= FROM: return V.fk(q, h)
        p, g = V.at(PART, t - FROM); w = min(1., (t - FROM) / IN_); w = w * w * (3 - 2 * w); sg = np.sign((q * p).sum(-1, keepdims=True)); sg[sg == 0] = 1; m = p * w + q * sg * (1 - w); return V.fk(m / np.linalg.norm(m, axis=-1, keepdims=True), g * w + h * (1 - w))
size = K.k / Body2("man").k
if a.scene:
    from scene import Scene
    from spear import LENGTH, palm, shaft, unit
    SC = Scene(*a.who.split(","), a.scene); out, BEFORE, HIT, mid, lies = SC.out, SC.t0, SC.hit, SC.mid, SC.lies; Rz, at, HELDON = np.eye(3), np.zeros(3), True; print("SCENE from %.2f to %.2f s, the shove at %s" % (SC.start, SC.end, SC.rollat))
elif SPEAR:   # it walks up with the spear as the clip begins with it (the game has its own low guard, point forward, much the same)
    import stage; z = np.load(f"{stage.WORK}/clips/{'ExecSpearHeld' if HELDON else 'ExecSpear'}.npz"); still = lambda x: np.repeat(x[:1], 40, 0); np.savez(f"{stage.WORK}/clips/SpearGuard.npz", names=z["names"], P=still(z["P"]), R=still(z["R"]), R0=z["R0"], H0=z["H0"]); stage.IDLE["two"] = "SpearGuard"
if not a.scene: BEFORE = 1.8 if HELDON else .6; COME = (lambda t: (-.35 * min(1, max(0, -t - .1)) ** 1, -1.35 * max(0, -t - .1))) if HELDON else None; out = played(K, a.clip, "Spear" if SPEAR else "Longsword", BEFORE, end=a.end, linger=a.linger, come=COME)[0]
if a.scene: pass
elif SPEAR:
    import spear
    from spear import LENGTH, palm, place, shaft, unit
    if HELDON: spear.SET, spear.FOOT_ON = spear.HELD['SET'], spear.HELD['FOOT_ON'] + .1
    HIT, Rz, at, mid = place(out, BEFORE, lies)
else:
    rows = [(z, r) for z, r in measure(a.clip, "Longsword", a.reach) if r]; HIT = rows[0][1][0]
    for _ in range(3): X = lies(HIT)[1]; neck = (X[I["neck_01"]] + X[I["head"]]) / 2; HIT = float(np.interp(neck[2] / size, [z for z, _ in rows], [r[0] for _, r in rows]))
    ahead, right, ca, sa = (float(np.interp(neck[2] / size, [z for z, _ in rows], [r[i] for _, r in rows])) for i in (1, 2, 3, 4))
    body = X[I["pelvis"]] - neck; to = -math.radians(a.turn); turn = to - math.atan2(body[1], body[0]); c, s = math.cos(turn), math.sin(turn); Rz = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
    at = np.array([ahead * size, -right * size, 0]) - Rz @ (neck * [1, 1, 0]); print(f"HIT {HIT:.3f} s, neck {neck[2]:.2f} m up")
    mid = np.array([ahead * size * .62, -right * size * .55, .8])
if a.clear:
    # Bones as rods: the gap between their skins (cm), below 0 where they would be in each other. The foot on the back and the spear in it are meant.
    ROD = dict(upperarm=("lowerarm", .05), lowerarm=("hand", .04), hand=("middle_01", .025), thigh=("calf", .075), calf=("foot", .05), foot=("ball", .035)); near = {}
    def gap(p, q, u, v): s = np.linspace(0, 1, 13)[:, None]; A, B = p + (q - p) * s, u + (v - u) * s; return np.linalg.norm(A[:, None] - B[None], axis=2).min()
    for i in range(0 if a.scene else int((BEFORE - .6) * FPS), len(out), 2):
        t = i / FPS - BEFORE; o = SC.killer(t)[1] if a.scene else out[i]["X"]; _, X = lies(t if HELDON else min(t, HIT)); X = X @ Rz.T + at; hold = palm(o, "r"); go = shaft(o)
        theirs = {f"{b}_{d}": (X[I[f"{b}_{d}"]], X[I[f"{c}_{d}"]], r) for b, (c, r) in ROD.items() for d in "lr"} | dict(head=(X[I["head"]], X[I["head"]] + unit(X[I["head"]] - X[I["neck_01"]]) * .1, .09), back=(X[I["pelvis"]], X[I["spine_03"]], .11), chest=(X[I["spine_03"]], X[I["neck_01"]], .10))
        mine = {f"{b}_{d}": (o[I[f"{b}_{d}"]], o[I[f"{c}_{d}"]], r) for b, (c, r) in ROD.items() for d in "lr" if b in ("thigh", "calf", "foot")} | dict(spear=(hold - go * .6, hold + go * (SC.reach(t) if a.scene else LENGTH), .015))
        for m_, (p, q, r) in mine.items():
            for n_, (u, v, z) in theirs.items(): near.setdefault((m_, n_), []).append((gap(p, q, u, v) - r - z, t))
    for k_, v in sorted(near.items(), key=lambda x: min(x[1])):
        bad = [t for g_, t in v if g_ < 0]
        if bad: print("NEAR %-9s %-11s %5.1f cm at %.2f s; touching %.2f to %.2f s" % (*k_, min(v)[0] * 100, min(v)[1], bad[0], bad[-1]))
    sys.exit()
if a.scene:
    import drive
    from gore import wet
    S_, victim = drive.SET, figs[1]; tip = lambda t: (lambda X: palm(X, "r") + shaft(X) * SC.reach(t))(SC.killer(t)[1]); D, X = lies(S_ + .05); victim.wound(D, X, tip(S_ + .05)); red = solid("wet", [(.905, .0268, .0063), (.97, .0248, .0058), (1.05, .0137, .0043), (1.1, .001, .0009)], wet("smear", True)); arm.append(red)
    for t0, n_, v_ in ((S_ + .1, 10, .9), (drive.OUT + .05, 12, .8), (drive.FREE - .05, 26, 1.5)): D, X = lies(t0); victim.spray(t0, victim.there(D, X) + [0, 0, .02], -shaft(SC.killer(t0)[1]), n_, v_, .30)
    if a.close: X = lies(S_)[1]; mid = X[I["spine_03"]] * [1, 1, 0] + [0, 0, .22]
yaw, up, far, lens = map(float, a.cam.split(",")); q, e = math.radians(yaw), math.radians(up); eye = Vector(mid) + far * Vector((math.cos(q) * math.cos(e), math.sin(q) * math.cos(e), math.sin(e))); R.cam(eye, Vector(mid), lens)
s0, s1 = map(float, a.range.split(",")); when = [float(x) for x in a.at.split(",")] if a.at else [s0 + i / a.fps for i in range(int(round((s1 - s0) * a.fps)))]; pi, pn = map(int, a.part.split("/"))
for k, t in enumerate(when):
    if k % pn != pi: continue
    o = out[int(np.clip(round((t + BEFORE) * FPS), 0, len(out) - 1))]; DK, XK = SC.killer(t) if a.scene else (o["D"], o["X"]); o = dict(o, D=DK, X=XK); figs[0].set(DK, XK); D, X = lies(t if HELDON else min(t, HIT)); D, X = Rz @ D, X @ Rz.T + at
    if a.scene:   # it bleeds from the first touch, more once the point is drawn out, and is afraid until then
        g = float(np.clip((t - S_) / 2.5, 0, 1)); h = float(np.clip((t - drive.OUT) / 1.5, 0, 1)); fear = float(np.clip((t - SC.start) / 1.2, .35, 1)) * (1 - .8 * float(np.clip((t - drive.FREE) / .6, 0, 1))); victim.show(D, X, 0. if t < S_ else (.07 + .17 * g + .09 * h) * V.k / Body2("man").k, .46 * float(np.clip((t - S_ - .6) / 4.6, 0, 1)) ** .6, fear); victim.fall(t); red.hide_render = bool(t < S_ + .1)
    else: figs[1].set(D, X)
    p, x = grip(o["X"]); z = o["X"][I["hand_r"]] - p; z = z - x * (z @ x); z /= np.linalg.norm(z); y = np.cross(z, x)  # the edge leads the knuckles
    if SPEAR: x = shaft(o["X"]); p = palm(o["X"], "r") + x * ((SC.reach(t) if a.scene else LENGTH) - L); z = o["X"][I["hand_r"]] - p; z -= x * (z @ x); z /= np.linalg.norm(z); y = np.cross(z, x)
    for m in arm: m.matrix_world = Matrix(((x[0], -z[0], -y[0], p[0]), (x[1], -z[1], -y[1], p[1]), (x[2], -z[2], -y[2], p[2]), (0, 0, 0, 1)))
    R.shot(f"{a.out}/{k:04d}.jpg")
print("FILMED", len(when))
