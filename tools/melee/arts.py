"""The martial arts (docs/design/martial-arts.md) as the game would draw them, out of the real sim (Tools/duel): every body in the scene, leaps and
whirls, whoever is thrown goes limp, fast moves smear.

  python3 tools/melee/arts.py pose SCENE            runs the sim and works out every frame (WORK/arts/SCENE.pkl), prints what clips
  blender -b -P tools/melee/arts.py -- draw SCENE OUT [--at 1.0,1.2] [--fps 30] [--part 0/3] [--size 960x540] [--samples 8] [--no-blur]

LIMP: the folder of limp.py (tools/executions), which wants `pip install mujoco`."""
import json, math, os, pickle, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np
from stage import *

OUT = WORK + "/arts"; DUEL = os.environ.get("DUEL", REPO + "/build/duel")
# play: what the hero does; crowd: x ahead, y to the right, weapon; cam: from where, at what (x along, y towards us, z), lens; wall: metres ahead, stuff; cut: seconds of it shown
SCENES = {
    "dash": dict(weapon="Melee_Longsword", play="wait15 DASH@8,0 wait25 DASH@-2,0 wait45", crowd="2.6,-.12,Melee_Gladius;4.2,-.25,Melee_Mace", cam=((3.2, 7.2, 1.7), (3.2, 0, .9), 30)),
    "wall": dict(weapon="Melee_Spear", play="wait15 DASH@8,0 wait45", crowd="5.2,-.45,Melee_Gladius", wall="3,WoodLog", cam=((7.6, 6.4, 1.9), (4., 0, .95), 30)),
    "leap": dict(weapon="Melee_Zeushammer", play="wait15 LEAP@6.5,0 wait50", crowd="7.3,-.1,Melee_Gladius;7.6,-1.7,Melee_Mace;6.,-1.6,none", cam=((3.9, 7.8, 2.), (3.9, 0, 1.25), 28)),
    "whirl": dict(weapon="Melee_Longsword", play="wait15 walk@6,0 WHIRL@8,0 wait20", crowd="2.3,-1.1,Melee_Gladius;3.8,-1.2,none;5.3,-1.,Melee_Mace", cam=((3.2, 6.2, 2.4), (3.2, 0, .85), 30)),
    "steel": dict(weapon="Melee_Longsword", play="wait15 STEEL@6,0 wait45", crowd="2.8,-.5,Melee_Gladius;5.,.9,none;7.4,-.3,Melee_Mace;5.6,-2.4,Melee_Gladius;2.4,-3.2,none", cam=((4.2, 8.6, 4.2), (4.2, 0.1, .5), 28)),
}
WHO = ("man", "tallman", "bigman", "tallman", "bigman", "tallman", "bigman")


def pose(name):
    s = SCENES[name]; os.makedirs(OUT, exist_ok=True); path = f"{OUT}/{name}.json"
    subprocess.run([DUEL, "--weapon", s["weapon"], "--foe-weapon", "none", "--no-foe", "--still", "--play", s["play"], "--crowd", s["crowd"], "--out", path, "--data", REPO + "/data"] + (["--wall", s["wall"]] if "wall" in s else []), check=True)
    j, F = run(path, who=WHO); rows = j["steps"]; per = FPS // 30; keep = [k for k in range(len(F)) if k != 1]
    print(name, len(rows), "steps; marks", [m[:2] for m in j["marks"]])
    for k in keep:
        seen = []
        for i, r in enumerate(rows):
            w = r[k][4] + ("/thrown" if r[k][14] else "")
            if not seen or seen[-1][1] != w: seen.append((i, w))
        print("  ", k, j["weapons"][k], seen)
    out = []
    for k in keep:
        fr = [(o["D"], o["X"]) for o in F[k].out]
        hit = next((i for i in range(1, len(rows)) if rows[i][k][14]), None)
        if hit is not None:
            sys.path.insert(0, os.environ.get("LIMP", HERE + "/../executions")); import limp
            g = (hit - 1) * per; b = Body2(WHO[k]).b; p, q = (np.array(rows[i][k][:2] + [rows[i][k][12]]) for i in (hit, hit + 1)); v = (q - p) * [30, -30, 30]
            lift = max(.5, (q - p)[2] * 30 + 4.9 / 30); v[2] = lift; print("   thrown", k, "at", round(hit / 30, 2), "s with", np.round(v, 1))
            D0, X0 = fr[g - 1]; still = (D0, X0 - v / FPS)
            fr[g:] = limp.fall(b, (still, (D0, X0)), (len(fr) - g) / FPS)[0][:len(fr) - g]
        out.append(fr)
    lows = [min(float(X[:, 2].min()) for D, X in fr) for fr in out]; print("   lowest joint", np.round(lows, 3))
    fast = np.zeros(len(out[0]))
    x = np.array([X[I["pelvis"]] for D, X in out[0]]); fast[1:] = np.linalg.norm(np.diff(x, axis=0), axis=1) * FPS
    hand = np.array([grip(X)[0] + grip(X)[1] * .8 for D, X in out[0]]); tip = np.r_[0, np.linalg.norm(np.diff(hand, axis=0), axis=1) * FPS]
    pickle.dump(dict(frames=out, weapons=[j["weapons"][k] for k in keep], who=[WHO[k] for k in keep], marks=j["marks"], wall=j["wall"], fast=fast, tip=tip, start=rows[0][0][:2]), open(f"{OUT}/{name}.pkl", "wb"))
    print("   fastest", round(fast.max(), 1), "m/s, the blade", round(tip.max(), 1))


def draw():
    import argparse, bpy, rend as R
    from mathutils import Matrix, Vector
    from pose import skin
    a = argparse.ArgumentParser(); a.add_argument("draw"); a.add_argument("scene"); a.add_argument("out"); a.add_argument("--at"); a.add_argument("--fps", type=int, default=30); a.add_argument("--part", default="0/1"); a.add_argument("--size", default="960x540")
    a.add_argument("--samples", type=int, default=8); a.add_argument("--no-blur", action="store_true"); a.add_argument("--cam"); a = a.parse_args(sys.argv[sys.argv.index("--") + 1:])
    S = pickle.load(open(f"{OUT}/{a.scene}.pkl", "rb")); s = SCENES[a.scene]; W, H = map(int, a.size.split("x")); R.start(W, H, a.samples); sc = R.sc; sc.render.threads_mode = "FIXED"; sc.render.threads = int(os.environ.get("THREADS", 2)); os.makedirs(a.out, exist_ok=True)
    x0, y0 = S["start"][0], -S["start"][1]; at = lambda p: Vector((x0 + p[0], y0 - p[1], p[2]))
    for o in list(sc.collection.objects):
        if o.type == "LIGHT": bpy.data.objects.remove(o)
    sun = bpy.data.lights.new("sun", "SUN"); sun.energy = 3.2; sun.angle = .02; sun.color = (1, .94, .84); o = bpy.data.objects.new("sun", sun); o.rotation_euler = (.75, .25, .5); sc.collection.objects.link(o)
    bpy.ops.mesh.primitive_plane_add(size=80, location=(x0, y0, 0)); g = bpy.context.object
    def tex(name, scale):
        m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); b.inputs["Roughness"].default_value = .85
        t = n.nodes.new("ShaderNodeTexImage"); t.image = R.img(f"{WORK}/ph/{name}.jpg"); t.projection = "BOX"; c = n.nodes.new("ShaderNodeTexCoord"); p = n.nodes.new("ShaderNodeMapping"); p.inputs["Scale"].default_value = (scale,) * 3
        n.links.new(c.outputs["Object"], p.inputs[0]); n.links.new(p.outputs[0], t.inputs[0]); n.links.new(t.outputs[0], b.inputs["Base Color"]); return m
    g.data.materials.append(tex("plastered_wall_02", .3))
    def metal(name, col, rough, metallic=1.): m = R.flat(name, col, rough); next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED").inputs["Metallic"].default_value = metallic; return m
    STEEL, WOOD = metal("steel", (.62, .63, .65), .28), metal("grip", (.09, .05, .03), .7, 0.)
    def bar(name, sections, mat):
        v = []; f = []
        for x, w, t in sections: v += [(x, w, 0), (x, 0, t), (x, -w, 0), (x, 0, -t)]
        for i in range(len(sections) - 1):
            for k in range(4): f.append((4 * i + k, 4 * i + (k + 1) % 4, 4 * i + 4 + (k + 1) % 4, 4 * i + 4 + k))
        f += [(3, 2, 1, 0), tuple(range(len(v) - 4, len(v)))]; me = bpy.data.meshes.new(name); me.from_pydata(v, [], f); me.materials.append(mat); o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); return o
    def weapon(kind):
        if kind == "none": return []
        if "hammer" in kind.lower(): return [bar("haft", [(-.55, .018, .018), (.75, .018, .018)], WOOD), bar("head", [(.68, .11, .06), (.70, .13, .075), (.84, .13, .075), (.86, .11, .06)], STEEL)]
        if "Spear" in kind: return [bar("haft", [(-.9, .015, .015), (.8, .015, .015)], WOOD), bar("point", [(.8, .02, .015), (.86, .035, .01), (1.1, .001, .001)], STEEL)]
        if "Mace" in kind: return [bar("haft", [(-.08, .016, .016), (.5, .016, .016)], WOOD), bar("head", [(.45, .03, .03), (.49, .065, .065), (.6, .065, .065), (.64, .03, .03)], STEEL)]
        long = "Longsword" in kind; L = 1.1 if long else .72; g = .14 if long else .06
        return [bar("grip", [(-g - .07, .024, .024), (-g - .03, .015, .013), (.05, .016, .013)], WOOD), bar("guard", [(.05, .085, .013), (.075, .085, .013)], STEEL), bar("blade", [(.075, .027, .006), (L * .75, .024, .005), (L * .93, .016, .004), (L, .001, .001)], STEEL)]
    figs = [R.Fig(cast.who(w)) for w in S["who"]]; arms = [weapon(w) for w in S["weapons"]]; n = len(S["frames"][0])
    # The wall: boards, a cell of five each; those of a broken cell fly.
    boards = []
    if S["wall"]:
        d = float(S["wall"].split(",")[0]); gone = {}
        for m in S["marks"]:
            if m[1] == "gone": gone |= {c: m[0] / 30 for c in m[2] if c not in gone}
        me = bpy.data.meshes.new("board"); bx = [(x, y, z) for x in (-.06, .06) for y in (-.097, .097) for z in (-1.3, 1.3)]; me.from_pydata(bx, [], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]); mt = tex("wood_floor_deck", .3); nt = mt.node_tree; mp = next(x for x in nt.nodes if x.type == "MAPPING"); oi = nt.nodes.new("ShaderNodeObjectInfo"); nt.links.new(oi.outputs["Random"], mp.inputs["Location"]); hs = nt.nodes.new("ShaderNodeHueSaturation"); hs.inputs["Saturation"].default_value = .55; ti = next(x for x in nt.nodes if x.type == "TEX_IMAGE"); bs = next(x for x in nt.nodes if x.type == "BSDF_PRINCIPLED"); nt.links.new(ti.outputs[0], hs.inputs["Color"]); nt.links.new(hs.outputs[0], bs.inputs["Base Color"]); mp.inputs["Rotation"].default_value = (math.pi / 2, 0, 0); me.materials.append(mt); rng = np.random.default_rng(3)
        base = math.floor(x0 + d) + .5
        for c in range(7):
            for b in range(5):
                for half in (0, 1) if c in gone else (None,):
                    o = bpy.data.objects.new("board", me); sc.collection.objects.link(o); p = np.array([base, -(27 + c + .1 + .2 * b), 1.3]); o.scale = (1, 1, 1)
                    if half is not None: o.scale = (1, 1, .5); p[2] = .65 + 1.3 * half
                    boards.append((o, p, gone.get(c), np.array([rng.uniform(2, 6), rng.uniform(-2, 2), rng.uniform(.5, 3.)]), rng.uniform(-6, 6, 3)))
    when = [float(x) for x in a.at.split(",")] if a.at else [i / a.fps for i in range(int(n / FPS * a.fps))]
    c = s["cam"]; R.cam(at(c[0]), at(c[1]), c[2]); pi, pn = map(int, a.part.split("/"))
    # The blur is Cycles' own: every body and thing as it stands when the shutter opens and when it shuts.
    from bpy_extras import anim_utils
    def ways(o): return list(anim_utils.action_get_channelbag_for_slot(o.animation_data.action, o.animation_data.action_slot).fcurves) if hasattr(anim_utils, "action_get_channelbag_for_slot") else list(o.animation_data.action.fcurves)
    sc.render.use_motion_blur = not a.no_blur; sc.render.motion_blur_shutter = 1.; sc.render.motion_blur_position = "CENTER"; sc.frame_set(1)
    keys = []
    for f in figs:
        for o in f.o:
            if a.no_blur: continue
            o.shape_key_add(name="open"); k = o.shape_key_add(name="shut"); d = o.data.shape_keys
            k.value = 0; k.keyframe_insert("value", frame=.5); k.value = 1; k.keyframe_insert("value", frame=1.5)
            for c in ways(d):
                for p in c.keyframe_points: p.interpolation = "LINEAR"
    def moved(o, M0, M1):
        o.rotation_mode = "QUATERNION"; q0 = None
        for fr, M in ((.5, M0), (1.5, M1)):
            o.location, q, o.scale = M.decompose()
            if q0 is not None and q0.dot(q) < 0: q.negate()
            q0 = q; o.rotation_quaternion = q
            for w in ("location", "rotation_quaternion"): o.keyframe_insert(w, frame=fr)
        for c in ways(o):
            for p in c.keyframe_points: p.interpolation = "LINEAR"
    def between(k, u):
        i = int(min(u, n - 1)); w = u - i; j = min(i + 1, n - 1); (D, X), (E, Y) = S["frames"][k][i], S["frames"][k][j]
        return D, X, E, Y, w
    def body(k, u):
        D, X, E, Y, w = between(k, u); A = skin(figs[k].b, D, X); return A if w < 1e-3 else [p * (1 - w) + q * w for p, q in zip(A, skin(figs[k].b, E, Y))]
    def held(k, u):
        D, X, E, Y, w = between(k, u); h = X * (1 - w) + Y * w; p, x = grip(h)
        if any(t in S["weapons"][k] for t in ("Spear", "hammer")) and np.linalg.norm(h[I["hand_l"]] - p) > .3: x = (h[I["hand_l"]] + h[I["middle_01_l"]]) / 2 - p; x = x / np.linalg.norm(x) * (1 if x @ grip(h)[1] > 0 else -1)
        z = h[I["hand_r"]] - p; z = z - x * (z @ x); z /= np.linalg.norm(z); y = np.cross(z, x)
        return Matrix(((x[0], z[0], y[0], p[0]), (x[1], z[1], y[1], p[1]), (x[2], z[2], y[2], p[2]), (0, 0, 0, 1)))
    def board(p, t, v, spin, u):
        q = p.copy(); r = np.zeros(3)
        if t is not None and u / FPS > t:
            e = u / FPS - t; land = (v[2] + math.sqrt(v[2] ** 2 + 19.62 * max(.01, p[2] - .08))) / 9.81; e = min(e, land); q = p + v * e - [0, 0, 4.905 * e * e]; f = e / land; r = spin * e * (1 - f) + np.array([math.pi / 2, 0, spin[2]]) * f; q[2] = max(q[2], .08 + .6 * abs(math.cos(r[0]) * math.cos(r[1])))
        return q, r
    from mathutils import Euler
    was = None; last = {}
    for k, t in enumerate(when):
        if k % pn != pi: continue
        u = t * FPS; e = .425 * FPS / a.fps; u0, u1 = (u, u) if a.no_blur else (max(0, u - e), min(n - 1, u + e))
        for q, f in enumerate(figs):
            A, B = body(q, u0), None if a.no_blur else body(q, u1)
            # Whoever hardly moves is drawn sharp, and whoever stands still as last time: both are much faster.
            fast = B is not None and max(float(np.abs(p - r).max()) for p, r in zip(A, B)) > .025
            if not fast: A = B = body(q, u)
            old = last.get(q)
            if old is not None and not fast and not old[0] and max(float(np.abs(p - r).max()) for p, r in zip(A, old[1])) < .002: continue
            last[q] = (fast, A)
            for i, o in enumerate(f.o):
                o.cycles.use_deform_motion = fast
                if a.no_blur: o.data.vertices.foreach_set("co", A[i].astype("f4").ravel())
                else:
                    kb = o.data.shape_keys.key_blocks; kb[0].data.foreach_set("co", A[i].astype("f4").ravel()); kb[1].data.foreach_set("co", B[i].astype("f4").ravel()); o.data.vertices.foreach_set("co", A[i].astype("f4").ravel())
                o.data.update()
            if arms[q]:
                M0, M1 = held(q, u0), held(q, u1)
                for m in arms[q]: moved(m, M0, M1)
        for o, p, g0, v, spin in boards:
            if g0 is None:
                if was is None: o.location = p
                continue
            (q0, r0), (q1, r1) = board(p, g0, v, spin, u0), board(p, g0, v, spin, u1); s0 = Matrix.Diagonal((1, 1, .5, 1))
            moved(o, Matrix.Translation(q0) @ Euler(r0).to_matrix().to_4x4() @ s0, Matrix.Translation(q1) @ Euler(r1).to_matrix().to_4x4() @ s0)
        was = k; sc.frame_set(1); R.shot(f"{a.out}/{k:04d}.jpg")
    print("FILMED", len(when))


if __name__ == "__main__":
    if "--" in sys.argv: draw()
    else:
        for name in sys.argv[2:]: pose(name)
