"""Cuffs, irons, collars, chain, rope, wall shackles and a shackle frame (docs/design/captives.md): every part is a profile swept along a path, so the sheet
runs on round every bend and the grain follows each timber. Metres, z 0 the ground, front at -Y.

    blender -b --factory-startup --python-exit-code 1 -P tools/captives/props.py -- <folder of sheets, T_KD_*_BaseColor.jpg> <out folder>

Writes <out>/<Name>/<Name>.glb, the sheets once in <out>/CP_Textures, assets/captives_art.json. What is worn on a limb has the limb's line as its z axis, its
middle at the origin, and the ring for its chain at +x; `RADIUS` is the limb it is made for (the game scales it to the limb it sits on)."""
import json, math, os, random, shutil, sys
import bpy, bmesh
import numpy as np
SHEETS, OUT = sys.argv[sys.argv.index("--") + 1:][:2]; REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); SHARED = "CP_Textures"; T = 2 * math.pi
# how many metres one picture of each sheet covers here (small things: a finer stretch of it)
METRES = dict(KD_Iron=.45, KD_IronWorn=.40, KD_IronRust=.6, KD_Cord=.10, KD_Timber=1.2, KD_BlackOak=.9, KD_HideWorn=.25)
RADIUS = dict(wrist=.034, ankle=.050, neck=.070); rng = random.Random(4)
V = lambda *a: np.array(a, float)
def unit(v): return v / max(1e-12, np.linalg.norm(v))


class Model:
    def __init__(s): s.v, s.f, s.uv, s.m, s.smooth = [], [], [], [], []
    def grid(s, P, uv, mat, closed_u=False, smooth=True):
        """P: rows x columns of points; uv the same with one column (and row) more where it closes."""
        n, k = P.shape[:2]; o = len(s.v); s.v += [tuple(p) for p in P.reshape(-1, 3)]; ku = k if closed_u else k - 1
        for i in range(n - 1):
            for j in range(ku): a, b = o + i * k + j, o + i * k + (j + 1) % k; s.f.append((a, b, b + k, a + k)); s.uv.append([uv[i][j], uv[i][j + 1], uv[i + 1][j + 1], uv[i + 1][j]]); s.m.append(mat); s.smooth.append(smooth)
    def sweep(s, prof, path, mat, closed=False, up=None, caps=True, smooth=False, scale=None, shift=None):
        """`prof` [(across, up)] closed, along `path`. `up`: the profile's second axis at each point (else carried along)."""
        prof = np.array(prof, float); path = np.array(path, float); n = len(path); M = METRES[mat]; off = rng.random() * 3 if shift is None else shift
        t = np.array([unit((path[(i + 1) % n] if closed or i < n - 1 else path[i]) - (path[i - 1] if closed or i else path[i])) for i in range(n)])
        if up is None:
            u = [unit(np.cross(t[0], V(0, 0, 1) if abs(t[0][2]) < .9 else V(1, 0, 0)))]
            for i in range(1, n): u.append(unit(u[-1] - t[i] * (u[-1] @ t[i])))
        else: u = [unit(np.array(up(i) if callable(up) else up, float) - t[i] * (np.array(up(i) if callable(up) else up, float) @ t[i])) for i in range(n)]
        u = np.array(u); w = np.cross(t, u); k = np.ones(n) if scale is None else np.array(scale); P = np.array([path[i] + k[i] * (prof[:, :1] * w[i] + prof[:, 1:] * u[i]) for i in range(n)])
        girth = np.r_[0, np.cumsum(np.linalg.norm(np.roll(prof, -1, 0) - prof, axis=1))]; run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]
        if closed: P = np.concatenate([P, P[:1]]); run = np.r_[run, run[-1] + np.linalg.norm(path[0] - path[-1])]
        uv = [[((g) / M + off, r / M + off * .7) for g in girth] for r in run]; s.grid(P, uv, mat, True, smooth)
        if not closed and caps:
            for e, r in ((0, -1), (n - 1, 1)):
                o = len(s.v); q = P[e]; s.v += [tuple(p) for p in q]; f = tuple(range(o, o + len(q))); g = [(a / M + off, b / M) for a, b in prof]; s.f.append(f if r > 0 else f[::-1]); s.uv.append(g if r > 0 else g[::-1]); s.m.append(mat); s.smooth.append(False)
    def bar(s, a, b, wide, thick, mat, up=(0, 0, 1), bevel=.004, wobble=0.):
        """A bevelled bar or timber from a to b; `wobble`: a hewn one's edges are not quite straight."""
        a, b = V(*a), V(*b); w, h, c = wide / 2, thick / 2, bevel; prof = [(-w + c, -h), (w - c, -h), (w, -h + c), (w, h - c), (w - c, h), (-w + c, h), (-w, h - c), (-w, -h + c)]; n = max(2, int(np.linalg.norm(b - a) / .08)) if wobble else 2
        path = [a + (b - a) * i / (n - 1) for i in range(n)]; k = [1 + wobble * rng.uniform(-1, 1) for _ in range(n)]; s.sweep(prof[::-1], path, mat, up=up, scale=k)
    def rod(s, path, r, mat, closed=False, sides=10): s.sweep([(r * math.cos(T * i / sides), r * math.sin(T * i / sides)) for i in range(sides)][::-1], path, mat, closed, smooth=True)
    def ring(s, at, axis, R, r, mat, n=20):
        x = unit(np.cross(axis, V(0, 0, 1) if abs(axis[2]) < .9 else V(1, 0, 0))); y = np.cross(unit(axis), x); s.rod([at + R * (x * math.cos(T * i / n) + y * math.sin(T * i / n)) for i in range(n)], r, mat, True, 8)
    def dome(s, at, out, r, h, mat):
        """A rivet or bolt head."""
        out = unit(V(*out)); x = unit(np.cross(out, V(0, 0, 1) if abs(out[2]) < .9 else V(1, 0, 0))); y = np.cross(out, x); M = METRES[mat]; off = rng.random(); rows = [(1., 0), (.96, .35), (.72, .78), (.35, .97), (.02, 1.)]; k = 10
        P = np.array([[V(*at) + r * q * (x * math.cos(T * j / k) + y * math.sin(T * j / k)) + out * h * z for j in range(k)] for q, z in rows]); uv = [[(r * q * math.cos(T * j / k) / M + off, r * q * math.sin(T * j / k) / M + off) for j in range(k + 1)] for q, z in rows]; s.grid(P, uv, mat, True)
    def build(s, name):
        me = bpy.data.meshes.new(name); me.from_pydata(s.v, [], s.f); names = sorted(set(s.m)); uv = me.uv_layers.new(name="UVMap"); uv.data.foreach_set("uv", np.array([c for f in s.uv for c in f], "f4").ravel())
        for n in names: me.materials.append(bpy.data.materials.get(n) or material(n))
        me.polygons.foreach_set("material_index", [names.index(x) for x in s.m]); me.polygons.foreach_set("use_smooth", s.smooth); me.validate(); bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4]); bm.to_mesh(me); bm.free()
        o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o); return o


def material(name):
    m = bpy.data.materials.new(name); m.use_nodes = True; N = m.node_tree; b = next(x for x in N.nodes if x.type == "BSDF_PRINCIPLED"); os.makedirs(f"{OUT}/{SHARED}", exist_ok=True)
    def tex(what, col):
        p = f"{OUT}/{SHARED}/T_{name}_{what}.jpg"
        if not os.path.exists(p): i = bpy.data.images.load(f"{SHEETS}/T_{name}_{what}.jpg"); i.scale(1024, 1024); i.filepath_raw = p; i.file_format = "JPEG"; i.save()
        t = N.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(p, check_existing=True); t.image.colorspace_settings.name = col; return t
    N.links.new(tex("BaseColor", "sRGB").outputs[0], b.inputs["Base Color"]); q = N.nodes.new("ShaderNodeSeparateColor"); N.links.new(tex("ORM", "Non-Color").outputs[0], q.inputs[0]); N.links.new(q.outputs[1], b.inputs["Roughness"]); N.links.new(q.outputs[2], b.inputs["Metallic"])
    n = N.nodes.new("ShaderNodeNormalMap"); N.links.new(tex("Normal", "Non-Color").outputs[0], n.inputs[1]); N.links.new(n.outputs[0], b.inputs["Normal"]); return m


def shackle(m, R, high, thick, cone=0., lock=True, rings=(0.,), ringR=.011, wire=.0035):
    """A band of two halves: rolled rims, a hinge on one side, a lock on the other, rivets, a staple and ring for the chain."""
    n, h, t = 48, high / 2, thick; prof = [(h, 0), (h * .96, t * .9), (h * .80, t), (h * .74, t * .72), (-h * .74, t * .72), (-h * .80, t), (-h * .96, t * .9), (-h, 0), (-h * .93, -t * .25), (h * .93, -t * .25)]
    for half in (0, 1):
        a0 = half * math.pi + math.radians(92); angles = [a0 + math.radians(176) * i / (n // 2) for i in range(n // 2 + 1)]; P = [V(R * math.cos(a) * 1.04, R * math.sin(a) * .97, 0) for a in angles]
        m.sweep([(-x, y) for x, y in prof], P, "KD_IronWorn", up=lambda i: V(math.cos(angles[i]), math.sin(angles[i]), cone))
        for da in (.16, .84):
            for z in (-.45, .45): a = a0 + math.radians(176) * da; d = V(math.cos(a), math.sin(a), 0); m.dome(V(R * 1.04 * d[0], R * .97 * d[1], 0) + d * t * .70 + V(0, 0, z * high), d, t * .75, t * .5, "KD_Iron")
    y = R * .97 + t * 1.1; k = t * 1.25      # the hinge: three knuckles on a pin
    for i in range(3): z = (i - 1) * high * .30; m.rod([V(0, y, z - high * .14), V(0, y, z + high * .14)], k, "KD_Iron", sides=12)
    m.rod([V(0, y, -h * 1.02), V(0, y, h * 1.02)], k * .5, "KD_IronWorn")
    for z in (-1, 1): m.dome(V(0, y, z * h * 1.02), (0, 0, z), k * .75, k * .5, "KD_Iron")
    if lock:     # two lugs and the lock's barrel between them
        for sx in (-1, 1): m.bar(V(sx * t * 1.3, -R * .97 - t * .2, 0), V(sx * t * 1.3, -R * .97 - t * 4.2, 0), t * 1.3, high * .55, "KD_IronWorn", bevel=t * .25)
        m.rod([V(-t * 4, -R * .97 - t * 2.9, 0), V(t * 4, -R * .97 - t * 2.9, 0)], t * 1.5, "KD_Iron", sides=14); m.ring(V(t * 4.02, -R * .97 - t * 2.9, 0), V(1, 0, 0), t * 1.15, t * .28, "KD_IronWorn", 14); m.dome(V(-t * 4, -R * .97 - t * 2.9, 0), (-1, 0, 0), t * 1.2, t * .6, "KD_IronWorn")
    for a in rings:
        d = V(math.cos(a), math.sin(a), 0); b = d * (R * 1.03 + t * .6); m.bar(b - V(0, 0, high * .30), b + V(0, 0, high * .30), t * 3.0, t * .9, "KD_Iron", up=d, bevel=t * .2); m.rod([b + V(0, 0, wire * 2.2 * s_) + d * q for s_, q in ((-1, 0), (-1, wire * 1.8), (-.6, wire * 3), (.6, wire * 3), (1, wire * 1.8), (1, 0))], wire * .9, "KD_IronWorn", sides=8)
        m.ring(b + d * (wire * 2 + ringR * .9), V(-d[1], d[0], 0), ringR, wire, "KD_IronWorn")


def stadium(L, W, n=9): r = W / 2; s = L / 2 - r; return [V(s + r * math.cos(a), r * math.sin(a), 0) for a in np.linspace(-math.pi / 2, math.pi / 2, n)] + [V(-s + r * math.cos(a), r * math.sin(a), 0) for a in np.linspace(math.pi / 2, 3 * math.pi / 2, n)]
def link(m, L, W, r):
    """One forged link along x, its weld a little thicker."""
    P = stadium(L - 2 * r, W - 2 * r); m.sweep([(r * math.cos(T * i / 9), r * math.sin(T * i / 9)) for i in range(9)][::-1], P, "KD_IronWorn", True, up=V(0, 0, 1), smooth=True, scale=[1.16 if i == 4 else 1.05 if i in (3, 5) else 1. for i in range(len(P))])


def strands(m, path, r, turns, closed=False):
    """A laid rope: three strands twisted round the path."""
    path = np.array(path); n = len(path); t = np.array([unit(path[min(n - 1, i + 1)] - path[max(0, i - 1)]) for i in range(n)]); u = [unit(np.cross(t[0], V(.3, .2, 1)))]
    for i in range(1, n): u.append(unit(u[-1] - t[i] * (u[-1] @ t[i])))
    run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]
    for k in range(3): a = T * (run / run[-1] * turns + k / 3); P = [path[i] + r * .48 * (u[i] * math.cos(a[i]) + np.cross(t[i], u[i]) * math.sin(a[i])) for i in range(n)]; m.rod(P, r * .56, "KD_Cord", sides=7)


def wrap(m, R, turns, r):
    """Turns of rope round a limb, no two lying quite alike, and the ends tucked under in a knot at +x."""
    n = turns * 26; w = r * 1.86; z0 = -turns * w / 2; P = [V((R + r * (.95 + .10 * math.sin(i * .31) + (.35 if (i // 26) == turns - 2 else 0) * math.sin(math.pi * (i % 26) / 26))) * np.array([math.cos(T * i / 26), math.sin(T * i / 26), 0]).tolist()[0], 0, 0) for i in range(1)]; P = []
    for i in range(n + 1): q = R + r * (.95 + .12 * math.sin(i * .31) + (.55 * math.sin(math.pi * (i % 26) / 26) if i // 26 == turns - 2 else 0)); P.append(V(q * math.cos(T * i / 26), q * math.sin(T * i / 26), z0 + w * i / 26 + r * .15 * math.sin(i * .17)))
    strands(m, P, r, turns * T * R / (r * 7)); x = R + r * 2.0
    strands(m, [V(x + r * 1.5 * math.cos(a) * (1 + .1 * math.sin(3 * a)), r * 2.0 * math.sin(a), z0 * .9 + (-2 * z0 * .9) * i / 39) for i, a in enumerate(np.linspace(-.5 * T, .9 * T, 40))], r * .95, 7)
    strands(m, [V(x + r, r * 1.5, -z0 * .5), V(x + r * 2.2, r * 3.2, -z0 * .2), V(x + r * 1.8, r * 4.6, z0 * .9), V(x + r * .8, r * 5.2, z0 * 2.2)], r * .9, 2)


def wall_ring(m, at, out, R=.034, r=.0065):
    """A forged plate with four bolts, a staple and a ring hanging from it."""
    at, out = V(*at), unit(V(*out)); s = unit(np.cross(V(0, 0, 1), out)); z = V(0, 0, 1)
    m.bar(at - z * .065, at + z * .065, .105, .009, "KD_Iron", up=out, bevel=.003); m.bar(at - z * .030 + out * .006, at + z * .030 + out * .006, .050, .010, "KD_IronWorn", up=out, bevel=.003)
    for a in (-1, 1):
        for b in (-1, 1): m.dome(at + s * a * .038 + z * b * .048 + out * .0045, out, .0085, .006, "KD_IronWorn")
    m.rod([at + s * x + out * y for x, y in ((-.016, 0), (-.016, .018), (-.008, .028), (.008, .028), (.016, .018), (.016, 0))], .0060, "KD_IronWorn"); m.ring(at + out * .026 - z * (R - .004), unit(out * .35 + z * .1 + s * 1.), R, r, "KD_IronWorn", 26)


UP_, LOW_ = (.66, 1.92), (.44, .12)     # clips.py: where the rings are
def wall_shackles(m):
    """Two wide, one deep, its back at y +.5 against the wall: iron straps bolted to the wall, four rings."""
    y = .470; out = (0, -1, 0)
    for z, half in ((UP_[1], .80), (LOW_[1], .58)):
        m.bar((-half, y, z), (half, y, z), .062, .012, "KD_Iron", up=(0, -1, 0), bevel=.003)
        for x in np.linspace(-half + .04, half - .04, 7): m.dome((x, y - .006, z), out, .010, .007, "KD_IronWorn")
    for x in (-.27, .27):
        m.bar((x, y + .004, LOW_[1] - .05), (x, y + .004, UP_[1] + .05), .050, .010, "KD_Iron", up=(0, -1, 0), bevel=.003)
        for z in np.linspace(.30, 1.76, 6): m.dome((x, y - .002, z), out, .009, .006, "KD_IronWorn")
    for x, z in (UP_, LOW_):
        for g in (-1, 1): wall_ring(m, (g * x, y - .008, z), out)


def frame_(m):
    """A standing frame of hewn timbers: two posts, a beam over and under, feet and braces, pegged and strapped with iron."""
    px = .80
    for g in (-1, 1):
        m.bar((g * px, .12, .02), (g * px, .12, 2.24), .125, .125, "KD_Timber", up=(0, -1, 0), bevel=.011, wobble=.018); m.bar((g * px, -.40, .055), (g * px, .48, .055), .13, .11, "KD_Timber", up=(0, 0, 1), bevel=.012, wobble=.018)
        m.bar((g * px, .435, .102), (g * px, .163, .86), .07, .08, "KD_Timber", up=(1, 0, 0), bevel=.008, wobble=.02); m.bar((g * (px - .05), .12, 1.72), (g * (px - .40), .12, 2.08), .07, .07, "KD_Timber", up=(0, -1, 0), bevel=.008, wobble=.02)
        for z in (.22, 2.0):
            m.bar((g * px - .068, .12, z), (g * px + .068, .12, z), .045, .139, "KD_Iron", up=(0, -1, 0), bevel=.002)
            for x in (-.04, .04): m.dome((g * px + x, .12 - .0695, z), (0, -1, 0), .010, .007, "KD_IronWorn")
        for z, x in ((2.14, .03), (2.14, -.03), (.145, .03), (.145, -.03)): m.rod([(g * px + x, .046, z), (g * px + x, .194, z)], .011, "KD_BlackOak", sides=8)
    m.bar((-px - .16, .12, 2.14), (px + .16, .12, 2.14), .115, .112, "KD_Timber", up=(0, -1, 0), bevel=.011, wobble=.016); m.bar((-px, .12, .145), (px, .12, .145), .09, .10, "KD_Timber", up=(0, -1, 0), bevel=.010, wobble=.018)
    for g in (-1, 1):
        wall_ring(m, (g * (px - .067), .12, UP_[1]), (-g, 0, 0)); wall_ring(m, (g * LOW_[0], .066, .15), (0, -1, 0))


def made(fn, *a, **k): m = Model(); fn(m, *a, **k); return m
MODELS = dict(Bound_Cuff=lambda: made(shackle, RADIUS["wrist"], .032, .0042), Bound_Iron=lambda: made(shackle, RADIUS["ankle"], .044, .0055, ringR=.014, wire=.0045), Bound_Collar=lambda: made(shackle, RADIUS["neck"], .042, .0050, cone=.10, rings=(0., math.pi), ringR=.018, wire=.005),
              Bound_Link=lambda: made(link, .034, .021, .0030), Bound_LinkHeavy=lambda: made(link, .050, .032, .0048), Bound_Wrap=lambda: made(wrap, RADIUS["wrist"], 4, .0052), Bound_Rope=lambda: made(strands, [V(x, 0, 0) for x in np.linspace(-.028, .028, 9)], .0052, .056 / (.0052 * 7)),
              WallShackles=lambda: made(wall_shackles), ShackleFrame=lambda: made(frame_))

if __name__ == "__main__":
    prep, art = {}, []
    for n, fn in MODELS.items():
        bpy.ops.wm.read_factory_settings(use_empty=True); rng.seed(n); o = fn().build(n); os.makedirs(f"{OUT}/{n}", exist_ok=True); bpy.ops.export_scene.gltf(filepath=f"{OUT}/{n}/{n}.glb", export_format="GLB", export_yup=True, export_materials="EXPORT", export_image_format="JPEG", export_tangents=True)
        held = n.startswith("Bound_"); f = f"assets/raw/codex/{n}"; print(n, len(o.data.polygons), [round(x, 3) for x in o.dimensions], flush=True)
        prep[n] = dict(kind="item" if held else "building", keepOrigin=True, sharedSlots=SHARED, lamps=False, tinted=True, **(dict(turn="none") if held else {}))
        art.append(dict(zip(("def", "credit", "art"), ("Toolkit" if held else n, "ours, tools/captives/props.py; surfaces: Poly Haven and ambientCG scans (CC0)", dict(name=n, fbx=f"{f}/{n}_Game.fbx", combine=True, slotTextureDir=f"assets/raw/codex/{SHARED}", sharedMaterialDir="/Game/Rim3D/Generated/Captives/Materials", normalOpenGL=True, nanite=not held, vertexTint="KD_", **(dict(kit=True, lods=[.4, .12]) if held else {}))))))
    json.dump(dict(note="What holds captives, written by tools/captives/props.py", prep=prep, buildings=art), open(REPO + "/assets/captives_art.json", "w"), indent=1); open(REPO + "/assets/captives_art.json", "a").write("\n")
