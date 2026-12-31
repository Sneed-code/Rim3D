"""Frames of a recorded duel: blender -b -P film.py -- duel.json OUT [--at 1.0,1.2 | --range 0,4 --fps 30] [--size 960x540]
[--no-feet] [--sheet] [--table old_MotionClips.json] [--samples 16]. Renders the pose the game would draw (stage.py)."""
import argparse, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stage import *
import rend as R, bpy
from mathutils import Matrix, Vector

a = argparse.ArgumentParser(); a.add_argument("duel"); a.add_argument("out"); a.add_argument("--at"); a.add_argument("--range"); a.add_argument("--fps", type=int, default=30); a.add_argument("--size", default="960x540")
a.add_argument("--no-feet", action="store_true"); a.add_argument("--table"); a.add_argument("--samples", type=int, default=12); a.add_argument("--weapons"); a.add_argument("--lens", type=float, default=40); a.add_argument("--side", type=float, default=-1.)
a.add_argument("--parry", action="store_true"); a.add_argument("--part", default="0/1"); a.add_argument("--light", type=float, default=1.); a = a.parse_args(sys.argv[sys.argv.index("--") + 1:])
if a.parry: import parry; run = lambda *q, **k: parry.run(*q, **k)[:2]
W, H = map(int, a.size.split("x")); j, F = run(a.duel, feet=not a.no_feet, table=clips(a.table) if a.table else None); os.makedirs(a.out, exist_ok=True)
R.start(W, H, a.samples)
bpy.context.scene.render.threads_mode = "FIXED"; bpy.context.scene.render.threads = int(os.environ.get("THREADS", 2))


if a.parry:  # these films look at arms and blades: brighter than the room's own light
    for l in bpy.data.lights: l.energy *= 2.2
for l in bpy.data.lights: l.energy *= a.light
GO = [float(v) for v in F[0].out[0]["X"][I["pelvis"]][:2]]


def tex(name, scale):
    m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); b.inputs["Roughness"].default_value = .8
    t = n.nodes.new("ShaderNodeTexImage"); t.image = R.img(f"{WORK}/ph/{name}.jpg"); c = n.nodes.new("ShaderNodeTexCoord"); p = n.nodes.new("ShaderNodeMapping"); p.inputs["Scale"].default_value = (scale,) * 3
    n.links.new(c.outputs["Object"], p.inputs[0]); n.links.new(p.outputs[0], t.inputs[0]); n.links.new(t.outputs[0], b.inputs["Base Color"]); return m


bpy.ops.mesh.primitive_plane_add(size=60, location=(*GO, 0)); bpy.context.object.data.materials.append(tex("wood_floor_deck", .45))
wall = 3.2 if a.side < 0 else -3.2
bpy.ops.mesh.primitive_plane_add(size=60, location=(GO[0], GO[1] + wall, 0), rotation=(math.pi / 2, 0, 0)); bpy.context.object.data.materials.append(tex("plastered_wall_02", .4))


def metal(name, col, rough, metallic=1.):
    m = R.flat(name, col, rough); next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED").inputs["Metallic"].default_value = metallic; return m


STEEL, WOOD = metal("steel", (.62, .63, .65), .28), metal("grip", (.09, .05, .03), .7, 0.)


def bar(name, sections, mat):
    """Cross-sections (along, half width, half thickness) from the grip's middle along +x."""
    v = []; f = []
    for x, w, t in sections: v += [(x, w, 0), (x, 0, t), (x, -w, 0), (x, 0, -t)]
    for i in range(len(sections) - 1):
        for k in range(4): f.append((4 * i + k, 4 * i + (k + 1) % 4, 4 * i + 4 + (k + 1) % 4, 4 * i + 4 + k))
    f += [(3, 2, 1, 0), tuple(range(len(v) - 4, len(v)))]; me = bpy.data.meshes.new(name); me.from_pydata(v, [], f); me.materials.append(mat); o = bpy.data.objects.new(name, me); R.sc.collection.objects.link(o); return o


def weapon(kind):
    if kind == "none": return []
    if "Hammer" in kind or "hammer" in kind: return [bar("haft", [(-.55, .018, .018), (.75, .018, .018)], WOOD), bar("head", [(.68, .11, .06), (.70, .13, .075), (.84, .13, .075), (.86, .11, .06)], STEEL)]
    if "Spear" in kind: return [bar("haft", [(-.9, .015, .015), (.8, .015, .015)], WOOD), bar("point", [(.8, .02, .015), (.86, .035, .01), (1.1, .001, .001)], STEEL)]
    if "Mace" in kind or "Club" in kind: return [bar("haft", [(-.08, .016, .016), (.5, .016, .016)], WOOD), bar("head", [(.45, .03, .03), (.49, .065, .065), (.6, .065, .065), (.64, .03, .03)], STEEL)]
    long = "Longsword" in kind or "Mono" in kind; L = 1.1 if long else .72; g = .14 if long else .06
    return [bar("grip", [(-g - .07, .024, .024), (-g - .03, .015, .013), (.05, .016, .013)], WOOD), bar("guard", [(.05, .085, .013), (.075, .085, .013)], STEEL), bar("blade", [(.075, .027, .006), (L * .75, .024, .005), (L * .93, .016, .004), (L, .001, .001)], STEEL)]


figs = [R.Fig(f.b.b) for f in F]; use = 2 if j.get("foe", 1) else 1; arms = [weapon(w) for w in j["weapons"]]
if use == 1:
    for o in figs[1].o + arms[1]: o.hide_render = True
n = len(F[0].out); dur = n / FPS
if a.at: when = [float(x) for x in a.at.split(",")]
else:
    s, e = map(float, (a.range or f"0,{dur}").split(",")); when = [s + i / a.fps for i in range(int((e - s) * a.fps))]
# Sparks where two weapons meet: a handful of hot streaks for a few frames (the game's own are particles).
hot = bpy.data.materials.new("spark"); hot.use_nodes = True; e = hot.node_tree.nodes.new("ShaderNodeEmission"); e.inputs[0].default_value = (1, .55, .16, 1); e.inputs[1].default_value = 30
hot.node_tree.links.new(e.outputs[0], next(x for x in hot.node_tree.nodes if x.type == "OUTPUT_MATERIAL").inputs[0]); rng = np.random.default_rng(3); SPARK = [(rng.normal(size=3) * [1, 1, .8] + [0, 0, .5], rng.uniform(1.2, 3.8)) for _ in range(26)]; sparks = []
for _ in SPARK: o = bar("spark", [(-.5, .0016, .0016), (.5, .0004, .0004)], hot); o.hide_render = True; sparks.append(o)
hits = [(q, i, x["touch"]) for q in range(2) for i, x in enumerate(F[q].out) if x.get("clash")]


def spark(f):
    now = next((h for h in hits if 0 <= f - h[1] < 9), None)
    for o, (way, speed) in zip(sparks, SPARK):
        o.hide_render = now is None
        if now is None: continue
        t = (f - now[1] + .6) / FPS; v = way / np.linalg.norm(way) * speed; at = now[2] + v * t + [0, 0, -4.9 * t * t]; v = v + [0, 0, -9.8 * t]; k = np.linalg.norm(v); o.rotation_mode = "QUATERNION"
        o.location = at; o.rotation_quaternion = Vector(v / k).to_track_quat("X", "Z"); o.scale = (max(.004, k * .010 * (1 - t / .16)), 1, 1)


pi, pn = map(int, a.part.split("/"))
cam = None; mid = None
for k, t in enumerate(when):
    f = min(n - 1, int(round(t * FPS))); c = np.mean([F[q].out[f]["X"][I["pelvis"]] for q in range(use)], 0)
    mid = c if mid is None else mid + (c - mid) * (1 if a.at else min(1, 3 / a.fps))
    if k % pn != pi: continue
    at = Vector((mid[0], mid[1] + a.side * 4.2, 1.45))
    if cam is None: R.cam(at, (mid[0], mid[1], .95), a.lens); cam = R.sc.camera
    cam.location = at; cam.rotation_euler = (Vector((mid[0], mid[1], .92)) - at).to_track_quat("-Z", "Y").to_euler()
    for q in range(use):
        o = F[q].out[f]; figs[q].set(o["D"], o["X"])
        if arms[q]:
            p, x = grip(o["X"]); h = o["X"]
            if "Spear" in j["weapons"][q] and np.linalg.norm(h[I["hand_l"]] - p) > .3:  # both hands are on a shaft (the game's hold)
                x = (h[I["hand_l"]] + h[I["middle_01_l"]]) / 2 - p; x /= np.linalg.norm(x)
                x = x * (1 if x @ grip(h)[1] > 0 else -1)
            if "way" in o: x = o["way"]
            z = h[I["hand_r"]] - p; z = z - x * (z @ x); z /= np.linalg.norm(z); y = np.cross(z, x)
            # The cutting edge leads the knuckles.
            M = Matrix(((x[0], z[0], y[0], p[0]), (x[1], z[1], y[1], p[1]), (x[2], z[2], y[2], p[2]), (0, 0, 0, 1)))
            for m in arms[q]: m.matrix_world = M
    spark(f)
    R.shot(f"{a.out}/{k:04d}.jpg")
print("FILMED", len(when))
