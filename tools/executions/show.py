"""Films an execution of acts.py cheaply (sneed 2026-12-26: "simple, low compute, I'm just looking at the thing you made"): the two people in their real clothes with the real
weapon on plain ground under one light, nothing else. About a second a picture and core at 640x360.

    blender -b -P show.py -- OUT NAME --who smith,drifter --shots "0,120,14,4.2,40; 3.9,60,10,3.4,40" [--range 0,6.5] [--part 0/4] [--at 1.2,4.1]
A shot: from second, the camera's way round (degrees), up, metres off, lens."""
import argparse, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from play import *
import bodies, rend as R, bpy, gore
from mathutils import Matrix, Vector

TEX = os.environ.get("EXECUTION_TEX", "/root/work/tex"); P = argparse.ArgumentParser(); P.add_argument("out"); P.add_argument("name"); P.add_argument("--who", default="smith,drifter"); P.add_argument("--clips", default=""); P.add_argument("--shots", default="0,120,14,4.4,40"); P.add_argument("--range"); P.add_argument("--at"); P.add_argument("--part", default="0/1"); P.add_argument("--wear", default="", help="wings and tails: killer:feather,victim:leather,victim:tail"); P.add_argument("--look", default="", help="plasma or zeus: what the weapon does besides"); P.add_argument("--fps", type=int, default=24); P.add_argument("--size", default="640x360"); P.add_argument("--samples", type=int, default=4)
a = P.parse_args(sys.argv[sys.argv.index("--") + 1:]); W, H = map(int, a.size.split("x")); os.makedirs(a.out, exist_ok=True); SPEAR = a.name.startswith("spear"); A = act(a.name, *a.who.split(","), (a.clips, a.clips + "V") if a.clips else None, look=a.look)      # spear, spear_back, spear_side
R.start(W, H, a.samples); sc = R.sc; sc.cycles.denoising_quality, sc.cycles.denoising_prefilter, sc.cycles.denoising_input_passes = "FAST", "NONE", "RGB_ALBEDO"; sc.render.threads_mode = "FIXED"; sc.render.threads = int(os.environ.get("THREADS", 1)); sc.cycles.max_bounces = 2; rng = np.random.default_rng(4)
for o in [o for o in sc.objects if o.type == "LIGHT"]: bpy.data.objects.remove(o)
bg = next(x for x in sc.world.node_tree.nodes if x.type == "BACKGROUND"); bg.inputs[0].default_value = (.60, .66, .74, 1); bg.inputs[1].default_value = .75
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 3.4; sun.data.angle = .05; sun.data.color = (1, .94, .85); sun.rotation_euler = (math.radians(46), 0, math.radians(-35)); sc.collection.objects.link(sun)


def scan(name, scale=1., tint=None, metal=0., rough=None):
    m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); c = n.nodes.new("ShaderNodeTexCoord"); mp = n.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (scale,) * 3; n.links.new(c.outputs["Object"], mp.inputs[0])
    def t(k, cs):
        f = f"{TEX}/{name}_{k}_1k.jpg"
        if not os.path.exists(f): return None
        x = n.nodes.new("ShaderNodeTexImage"); x.image = R.img(f, cs); x.projection = "BOX"; x.projection_blend = .2; n.links.new(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    d, r = t("diff", "sRGB"), t("rough", "Non-Color")
    if d and tint: x = n.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"; x.blend_type = "MULTIPLY"; x.inputs[0].default_value = 1; x.inputs[7].default_value = (*tint, 1); n.links.new(d, x.inputs[6]); d = x.outputs[2]
    if d: n.links.new(d, b.inputs["Base Color"])
    else: b.inputs["Base Color"].default_value = (*(tint or (.3, .3, .3)), 1)
    if r: n.links.new(r, b.inputs["Roughness"])
    b.inputs["Metallic"].default_value = metal; return m


bpy.ops.mesh.primitive_plane_add(size=60); bpy.context.object.data.materials.append(scan("dirt_floor", .5))
# The weapon, along +x from the right palm, the edge toward +y.
def polished(m):
    """The scanned plate is rusty; a kept blade is bright steel with only its scratches."""
    n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); l = b.inputs["Base Color"].links[0]; x = n.nodes.new("ShaderNodeHueSaturation"); x.inputs["Saturation"].default_value = .12; x.inputs["Value"].default_value = 2.2; n.links.new(l.from_socket, x.inputs["Color"]); n.links.new(x.outputs[0], b.inputs["Base Color"]); return m


MET, WOOD, LEA, DARK = polished(scan("metal_plate", 5, None, .7)), scan("dark_wood", 4), scan("brown_leather", 7, (.10, .055, .03)), scan("blue_metal_plate", 5, (.42, .42, .45), .9)


def solid(rows, mat, sides=4):
    v, f = [], []
    for x, wd, th in rows:
        for k in range(sides): q = 2 * math.pi * k / sides; v.append((x, wd * math.cos(q), th * math.sin(q)))
    for i in range(len(rows) - 1):
        for k in range(sides): f.append((sides * i + k, sides * i + (k + 1) % sides, sides * (i + 1) + (k + 1) % sides, sides * (i + 1) + k))
    f += [tuple(range(sides))[::-1], tuple(range(len(v) - sides, len(v)))]; me = bpy.data.meshes.new("solid"); me.from_pydata(v, [], f); me.materials.append(mat); o = bpy.data.objects.new("solid", me); sc.collection.objects.link(o)
    if sides > 4: me.polygons.foreach_set("use_smooth", [len(p.vertices) == 4 for p in me.polygons])
    return o


def block(x0, x1, wd, th, mat, bevel=.008, side=0.):
    bpy.ops.mesh.primitive_cube_add(size=1); o = bpy.context.object; o.scale = (x1 - x0, 2 * wd, 2 * th); o.location = ((x0 + x1) / 2, side, 0); bpy.ops.object.transform_apply(location=True, scale=True); o.data.materials.append(mat); b = o.modifiers.new("b", "BEVEL"); b.width = bevel; b.segments = 2; return o


def plate(pts, th, mat):
    n = len(pts); v = [(x, y, th * t) for x, y, t in pts] + [(x, y, -th * t) for x, y, t in pts]; f = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i)[::-1] for i in range(n)]; me = bpy.data.meshes.new("plate"); me.from_pydata(v, [], f); me.materials.append(mat); o = bpy.data.objects.new("plate", me); sc.collection.objects.link(o); return o


def turned_plate(pts, th, mat, deg):
    o = plate(pts, th, mat); q = math.radians(deg); me = o.data
    for v in me.vertices: y, z = v.co.y, v.co.z; v.co.y, v.co.z = y * math.cos(q) - z * math.sin(q), y * math.sin(q) + z * math.cos(q)
    return o


wrap = lambda x0, x1, r=.015: solid([(x0 + (x1 - x0) * i / 24, r * (1 + .07 * (i % 2)), r * .85 * (1 + .07 * (i % 2))) for i in range(25)], LEA, 10)
def make(kind):
    if kind == "Spear": return [solid([(-.95, .010, .010), (-.945, .0150, .0150)] + [(-.93 + 1.75 * i / 40, .0150 + .0006 * math.sin(i * 2.1), .0150 + .0006 * math.sin(i * 1.3 + 1)) for i in range(41)], WOOD, 12), wrap(.70, .83, .0175), solid([(.80, .0185, .0185), (.86, .016, .014), (.89, .012, .009)], DARK, 12), solid([(.87, .010, .006), (.91, .026, .0055), (.97, .024, .005), (1.05, .013, .0035), (1.1, .0008, .0006)], MET)]
    if kind is None: return []
    if kind == "Mace": return [solid([(-.16, .010, .010), (-.155, .017, .017), (-.13, .015, .015), (.10, .0135, .0135), (.44, .013, .013), (.60, .014, .014)], WOOD, 12), wrap(-.13, .08, .0165), solid([(.44, .016, .016), (.455, .026, .026), (.60, .030, .030), (.625, .022, .022), (.65, .006, .006)], DARK, 14)] + [turned_plate([(.455, .020, 1), (.49, .062, .6), (.55, .070, .5), (.60, .058, .6), (.622, .018, 1)], .006, MET, k * 60) for k in range(6)]
    if kind == "Hatchet": L, k = .55, 1.0; return [solid([(-.13, .018, .013), (-.08, .015, .012), (.1, .0145, .0115), (L - .02, .0155, .0115), (L + .04, .0165, .012)], WOOD, 12), wrap(-.10, .06, .016), block(L - .05, L + .032, .030, .021, DARK, .006), plate([(L - .042, .02, 1), (L - .028, .055, .7), (L - .075, .118, .05), (L - .02, .130, .05), (L + .045, .126, .05), (L + .07, .108, .05), (L + .028, .055, .7), (L + .023, .02, 1)], .015, MET)]
    if kind in ("Longsword", "Sword"): L = 1.10 if kind == "Longsword" else .80; q = 0. if L > 1 else .10; return [wrap(-.20 + q, .05), solid([(-.21 + q, .006, .006), (-.20 + q, .021, .019), (-.18 + q, .024, .021), (-.165 + q, .015, .013)], DARK, 12), solid([(.045, .010, .010), (.05, .10, .012), (.066, .10, .012), (.071, .012, .010)], DARK, 8), solid([(.066, .026, .0055), (L * .55, .0234, .005), (L * .86, .0177, .004), (L * .95, .011, .003), (L, .0008, .0006)], MET), solid([(.07, .007, .0062), (L * .62, .005, .0052)], DARK)]
    if kind == "Axe":
        L, k = .74, 1.35; return [solid([(-.42, .021, .014), (-.3, .016, .012), (0, .016, .0125), (L - .02, .017, .0125), (L + .05, .018, .013)], WOOD, 12), wrap(-.36, -.10, .017), block(L - .055 * k, L + .035 * k, .034, .024, DARK, .008), plate([(L - .045 * k, .02, 1), (L - .030 * k, .06 * k, .7), (L - .10 * k, .135 * k, .05), (L - .03 * k, .150 * k, .05), (L + .05 * k, .145 * k, .05), (L + .085 * k, .125 * k, .05), (L + .030 * k, .06 * k, .7), (L + .025 * k, .02, 1)], .018, MET), block(L - .03, L + .02, .022, .018, DARK, .005, -.045)]
    if kind == "Hammer": return [solid([(-.46, .019, .017), (-.1, .017, .015), (.80, .018, .016)], WOOD, 14), wrap(-.40, -.12, .019), block(.70, .86, .125, .062, DARK, .014), block(.73, .83, .085, .066, MET, .006), solid([(.855, .026, .024), (.885, .022, .020), (.89, .006, .006)], MET, 12)]


arm = make("Spear" if SPEAR else WEAPON[a.name][0]); killer = R.Fig(A.K.b); hit = A.hit
if SPEAR:      # it bleeds from the first touch, more once the point is drawn out
    victim = gore.Bleeds(A.V.b, A.size[1]); victim.wound(*A.lies(hit + .05), A.point(hit + .05)); red = solid([(.905, .0268, .0063), (.97, .0248, .0058), (1.05, .0137, .0043), (1.1, .001, .0009)], gore.wet("smear", True)); arm.append(red)
    for t0, n, v in ((hit + .1, 10, .9), (A.out + .05, 12, .8), (A.free - .05, 26, 1.5)): victim.spray(t0, victim.there(*A.lies(t0)) + [0, 0, .02], -A.weapon(t0)[1], n, v, .30)
else:
    victim = gore.Parts(A.V.b, A.size[1], TEX, A.cutoff()); at = A.spot(A.lies(hit)[1]) if hasattr(A, "spot") else A.marks(*A.lies(hit))[1]; BLOWS = A.a.get("blows", ()); cutaway = {"slash1": [2.6 + .22 * i for i in range(10)], "axe1": BLOWS[:-1]}.get(a.name, ())
    for t0 in cutaway: D, X = A.lies(t0); victim.spray(t0, A.marks(D, X)[1] + [0, 0, .01], np.array([.5, -.2, .35]), 5 if a.name == "slash1" else 16, 1.2, .35, .005, .15 if a.name == "slash1" else .05)
    if BLOWS and not A.cutoff():
        for i, t0 in enumerate(BLOWS[:-1]): D, X = A.lies(t0); victim.spray(t0, A.marks(D, X)[1], np.array([.4, .3, .3]), 3 + 4 * i, 1.4, .5, .005, .04)
    if a.name == "fists": victim.spray(hit, at, np.array([.4, .4, .3]), 14, 1.4, .5, .005, .05)
    elif A.cutoff():
        for t0, n, v, w in ((hit, 60, 2.2, .7), (hit + .14, 40, 1.9, .45), (hit + .34, 36, 1.5, .4), (hit + .6, 24, 1.1, .35)): Q = A.lies(t0); victim.spray(t0, Q[1][I["neck_01"]], unit(Q[1][I["neck_01"]] - Q[1][I["spine_03"]]) + [0, 0, .2], n, v, w, .007, .2)
    else: victim.spray(hit, at, np.array([0, 0, .5]), 90, 1.6, 1.4, .007, .06); victim.spray(hit + .05, at, np.array([0, .4, .3]), 30, 1.1, .8, .006, .3)
# A plasma blade burns the cut shut: hardly any blood, embers and a glow. A Zeus hammer strikes with lightning.
PLASMA, ZEUS = a.look == "plasma", a.look == "zeus"


def glowing(name, col, power): m = bpy.data.materials.new(name); m.use_nodes = True; b = next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED"); b.inputs["Base Color"].default_value = (*col, 1); b.inputs["Emission Color"].default_value = (*col, 1); b.inputs["Emission Strength"].default_value = power; return m


if PLASMA:
    L_ = WEAPON[a.name][1]; edge = solid([(.075, .030, .0035), (L_ * .55, .0275, .0033), (L_ * .86, .022, .003), (L_ * .96, .014, .0025), (L_ + .006, .002, .001)], glowing("plasma", (.12, .55, 1.), 9.)); arm.append(edge); victim.drops, cold = victim.drops[::9], victim.drops
    for *_, o, q in cold:
        if not any(o is z[-2] for z in victim.drops): bpy.data.objects.remove(o); bpy.data.objects.remove(q)
    if A.cutoff():      # the burnt flesh glows, then dies down
        for o, *_ in victim.caps: m = o.data.materials[0]; b = next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED"); b.inputs["Base Color"].default_value = (.03, .015, .01, 1); [m.node_tree.links.remove(l) for l in list(b.inputs["Base Color"].links)]; b.inputs["Emission Color"].default_value = (1., .22, .03, 1); b.inputs["Roughness"].default_value = .9; victim.hot = getattr(victim, "hot", []) + [b.inputs["Emission Strength"]]
if ZEUS:
    arc = bpy.data.curves.new("arc", "CURVE"); arc.dimensions = "3D"; arc.bevel_depth = .0035; arc.materials.append(glowing("arc", (.55, .75, 1.), 60.)); arcs = bpy.data.objects.new("arc", arc); sc.collection.objects.link(arcs); flash = bpy.data.objects.new("flash", bpy.data.lights.new("flash", "POINT")); flash.data.color = (.6, .78, 1.); flash.data.shadow_soft_size = .08; sc.collection.objects.link(flash)


def lightning(t, X, tip):
    """Between the hammer and the body, for as long as it jolts; a few small ones round the hammer before."""
    arc.splines.clear(); r = np.random.default_rng(int(t * 1000)); u = t - hit; live = 0 <= u < 1.; flash.data.energy = (260 * math.exp(-u * 7) + 30 * r.random()) * (u < .9) if live else 1.5 * r.random(); flash.location = Vector(tip + [0, 0, .12]); ends = [(tip, X[I[b]]) for b in r.choice(["head", "spine_03", "hand_l", "hand_r", "pelvis", "calf_l", "calf_r", "neck_01"], 5 if u < .25 else 3)] if live and u < .9 else [(tip + r.normal(size=3) * .06, tip + r.normal(size=3) * .10) for _ in range(2)]
    if live and u >= .25: ends = [(X[I[b]] + r.normal(size=3) * .05, X[I[c]]) for b, c in (("head", "hand_l"), ("spine_03", "calf_r"), ("pelvis", "hand_r"))]
    for p, q in ends:
        n = 9; k = np.linspace(0, 1, n)[:, None]; way = p * (1 - k) + q * k + r.normal(size=(n, 3)) * .035 * np.sin(np.pi * k) + [0, 0, .05] * np.sin(np.pi * k); s_ = arc.splines.new("POLY"); s_.points.add(n - 1); s_.points.foreach_set("co", np.c_[way, np.ones(n)].astype("f4").ravel())


if a.wear:      # wings and tails: "killer:feather,victim:leather,victim:tail"
    import wear
    worn = []
    for who, what in (x.split(":") for x in a.wear.split(",")):
        b = (A.K if who == "killer" else A.V).b
        if what == "tail":
            T_ = wear.Tail(A, who); z = T_.z; me = bpy.data.meshes.new("tail"); me.from_pydata(z["tail"].tolist(), [], [tuple(q) if q[3] != q[0] else tuple(q[:3]) for q in z["tail_f"].tolist()]); me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); o = bpy.data.objects.new("tail", me); sc.collection.objects.link(o); m = bpy.data.materials.new("coat"); m.use_nodes = True; n = m.node_tree; q = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); q.inputs["Base Color"].default_value = (.045, .030, .020, 1); q.inputs["Roughness"].default_value = .6; me.materials.append(m)
            lock = z["tail_lock"]; h = bpy.data.curves.new("fur", "CURVE"); h.dimensions = "3D"; h.bevel_depth = .0013; h.bevel_resolution = 0; h.materials.append(m); H_ = bpy.data.objects.new("fur", h); sc.collection.objects.link(H_)
            for _ in lock: c = h.splines.new("POLY"); c.points.add(4); c.points.foreach_set("radius", [1., .95, .8, .5, .1])
            worn.append((who, what, T_, o, H_))
        else:
            G = wear.Wings(b, what); z = G.z; me = bpy.data.meshes.new("wings"); e = np.r_[0, np.cumsum(z["ls"])]; lv = z["lv"]; me.from_pydata(G.p.tolist(), [], [tuple(map(int, lv[i:j])) for i, j in zip(e[:-1], e[1:])]); me.uv_layers.new().data.foreach_set("uv", z["uv"].astype("f4").ravel())
            for pic in (("T_HarpyFeather.png", None) if what == "feather" else ("T_LeatherWing.png", "T_LeatherSkin.png", None)):
                m = bpy.data.materials.new("wing"); m.use_nodes = True; n = m.node_tree; q = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); q.inputs["Roughness"].default_value = .7
                if pic: t = n.nodes.new("ShaderNodeTexImage"); t.image = R.img(f"{wear.WEAR}/{pic}"); g_ = n.nodes.new("ShaderNodeRGBToBW"); c_ = n.nodes.new("ShaderNodeValToRGB"); n.links.new(t.outputs[0], g_.inputs[0]); n.links.new(g_.outputs[0], c_.inputs[0]); n.links.new(c_.outputs[0], q.inputs["Base Color"]); lo, hi = ((.018, .011, .007), (.30, .19, .11)) if what == "feather" else ((.010, .012, .008), (.10, .085, .045)); c_.color_ramp.elements[0].color = (*lo, 1); c_.color_ramp.elements[1].color = (*hi, 1); c_.color_ramp.elements[1].position = .7      # the picture holds masks, not colours
                else: q.inputs["Base Color"].default_value = (.12, .07, .04, 1)
                if pic and "Feather" in pic: n.links.new(t.outputs[1], q.inputs["Alpha"])
                me.materials.append(m)
            me.polygons.foreach_set("material_index", z["mi"].astype("i4")); me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); o = bpy.data.objects.new("wings", me); sc.collection.objects.link(o); worn.append((who, what, G, o, None))


def dress(t):
    if not a.wear: return
    for who, what, G, o, fur in worn:
        D, X = (A.killer if who == "killer" else A.lies)(t)
        if what == "tail": o.data.vertices.foreach_set("co", G.skin(G.z["tail"], t, D).astype("f4").ravel()); q = G.furry(t, D); [c.points.foreach_set("co", np.c_[k, np.ones(5)].astype("f4").ravel()) for c, k in zip(fur.data.splines, q)]; o.data.update(); continue
        o.data.vertices.foreach_set("co", G.now(who, a.name, t, A.hit, D, X).astype("f4").ravel()); o.data.update()


shots = [tuple(map(float, x.split(","))) for x in a.shots.split(";")]; s0, s1 = map(float, a.range.split(",")) if a.range else (getattr(A, 'start', 0.), A.end + 1.); when = [float(x) for x in a.at.split(",")] if a.at else [s0 + i / a.fps for i in range(int(round((s1 - s0) * a.fps)))]; pi, pn = map(int, a.part.split("/")); R.cam(Vector((1, 1, 1)), Vector((0, 0, 0)), 40); ready = 0.


LIMBS = [i for i, b in enumerate(BONES) if b.split("_")[0] in ("head", "pelvis", "foot", "ball", "hand", "calf", "neck", "lowerarm")]
_seen = {}


def aim(t):
    """Each shot has one still camera. It stands so far off that everything that happens in the shot is in the picture ("far" is the least)."""
    i = max(k for k, x in enumerate(shots) if x[0] <= max(t, shots[0][0])); t0, yaw, up, far, lens = shots[i]
    if i not in _seen:
        t1 = min(shots[i + 1][0] if i + 1 < len(shots) else A.end, s1); Q = []
        for q in np.linspace(t0, max(t0 + .1, t1), 14): p, w = A.weapon(q) if SPEAR else grip(A.killer(q)[1]); X = A.killer(q)[1]; Q += [X[LIMBS], A.lies(q)[1][LIMBS], X[[I["head"]]] + [0, 0, .24], [p + w * .75]] + ([h[1][None]] if (h := A.head_at(q)) else [])
        Q = np.concatenate(Q); q, e = math.radians(yaw), math.radians(up); back = np.array([math.cos(q) * math.cos(e), math.sin(q) * math.cos(e), math.sin(e)]); right = np.array([-math.sin(q), math.cos(q), 0]); over = np.cross(back, right); tx = 18 / lens * .90; ty = tx * H / W; x, y, z = Q @ right, Q @ over, Q @ back
        # the eye at (cx, cy, d): every point inside the four sides
        d = max(far, *(((u / w_ + z).max() + (-u / w_ + z).max()) / 2 + 0. for u, w_ in ((x, tx), (y, ty)))); c = [((u - w_ * (d - z)).max() + (u + w_ * (d - z)).min()) / 2 for u, w_ in ((x, tx), (y, ty))]
        d = max(far + z.mean(), d); _seen[i] = right * c[0] + over * c[1] + back * d, back
    eye, back = _seen[i]; c = sc.camera; c.location = Vector(eye); c.data.lens = lens; c.rotation_euler = Vector(-back).to_track_quat("-Z", "Y").to_euler()


for k, t in enumerate(when):
    if k % pn != pi: continue
    aim(t); D, X = A.killer(t); killer.set(D, X); p, x = A.weapon(t) if arm else (np.zeros(3), np.array([1., 0, 0])); p = p + x * (A.S.reach(t) - 1.1 if SPEAR else 0.); z = X[I["hand_r"]] - p; z -= x * (z @ x); z /= np.linalg.norm(z); y = np.cross(z, x)     # the edge leads the knuckles
    for m in arm: m.matrix_world = Matrix(((x[0], -z[0], -y[0], p[0]), (x[1], -z[1], -y[1], p[1]), (x[2], -z[2], -y[2], p[2]), (0, 0, 0, 1)))
    dress(t); D, X = A.lies(t)
    if ZEUS: lightning(t, X, p + x * WEAPON[a.name][1] * .92)
    for i in getattr(victim, "hot", []): i.default_value = 2.5 * math.exp(-max(0., t - hit) / 1.1)
    if SPEAR:
        g, h = float(np.clip((t - hit) / 2.5, 0, 1)), float(np.clip((t - A.out) / 1.5, 0, 1)); fear = float(np.clip((t - A.start) / 1.2, .35, 1)) * (1 - .8 * float(np.clip((t - A.free) / .6, 0, 1)))
        victim.show(D, X, 0. if t < hit else (.07 + .17 * g + .09 * h) * A.size[1], .46 * float(np.clip((t - hit - .6) / 4.6, 0, 1)) ** .6, fear); victim.fall(t); red.hide_render = bool(t < hit + .1); R.shot(f"{a.out}/{k:04d}.jpg"); continue
    g = float(np.clip((t - hit) / 2.6, 0, 1)); fear = float(np.clip(t / .8, .3, 1)) if t < hit else .3 * float(np.clip(1 - (t - hit) / .8, 0, 1)); H_ = A.V.b["head"]
    for s in victim.stain: s[:] = 0
    begun = sum(t >= x for x in (cutaway if A.cutoff() else BLOWS)); full = len(cutaway if A.cutoff() else BLOWS) or 1; face = H_[I["head"]] + [0, -.08, .07]
    if t >= hit and a.name != "fists": victim.soak(victim.cut if A.cutoff() else H_[I["head"]] + [0, -.05, .08], 1., .09 + .17 * g)
    elif begun: victim.soak(victim.cut + [0, -.03, 0] if A.cutoff() else face, .75 + .25 * begun / full, (.05 if A.cutoff() else .04) + .07 * begun / full + (.03 * g if t >= hit else 0))
    c = X[I["neck_01"]] * .8 + X[I["spine_03"]] * .2; dent = 0. if A.cutoff() or a.name == "fists" else (min(1., (t - hit + .01) / .05) * .9 if t > hit - .01 else .16 * max(0, begun - 1)); down = np.array([0, 0, -1.]); broken = (dent, down, X[I["head"]] + D[I["head"]] @ np.array([0, 0, .09])) if dent > 0 else None
    if a.name == "blunt1" and broken: broken = (dent, down, X[I["head"]] + D[I["head"]] @ np.array([0, 0, .10]))
    size = .44 if A.cutoff() else .10 if a.name == "fists" else .30; early = .10 * begun / full if a.name in ("slash1", "axe1", "blunt1") else 0.
    victim.show(D, X, fear, A.head_at(t) if A.cutoff() else None, broken, (c[0], c[1], (.12 if PLASMA else 1.) * max(early, size * float(np.clip((t - hit - .35) / 3, 0, 1)) ** .6))); victim.fall(t); R.shot(f"{a.out}/{k:04d}.jpg")
print("FILMED", len(when))
