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
GUARD_HIGH, GUARD_SPARE = 0., .18  # MartialHands.cpp guardBall, for somebody 1.80 m tall
SCENES = {
    "dash": dict(weapon="Melee_Longsword", play="wait15 DASH@8,0 wait25 DASH@-2,0 wait45", crowd="2.6,-.12,Melee_Gladius;4.2,-.25,Melee_Mace", loose="1,1,Cloth;1.6,-1,WoodLog;3,1,Cloth;4,-1.2,Steel;4.6,1.2,WoodLog;5.6,1,Cloth;6,-1,Cloth", cam=((3.2, 7.2, 1.9), (3.2, 0, .8), 30)),
    "wall": dict(weapon="Melee_Spear", play="wait15 DASH@8,0 wait45", crowd="5.2,-.45,Melee_Gladius", wall="3,WoodLog", cam=((7.6, 6.4, 1.9), (4., 0, .95), 30)),
    "leap": dict(weapon="Melee_Zeushammer", play="wait15 LEAP@6.5,0 wait50", crowd="7.3,-.1,Melee_Gladius;7.6,-1.7,Melee_Mace;6.,-1.6,none", loose="5,1.3,Cloth;4.,-1,WoodLog;8,1.8,Cloth;7,2.6,WoodLog;3.,1.6,Steel;9,.8,Cloth;6,3,Cloth", cam=((4.6, 8.6, 2.6), (4.6, 0, 1.05), 27)),
    "whirl": dict(weapon="Melee_Longsword", play="wait15 walk@6,0 WHIRL@8,0 wait20", crowd="2.3,-1.1,Melee_Gladius;3.8,-1.2,none;5.3,-1.,Melee_Mace", cam=((3.2, 6.2, 2.4), (3.2, 0, .85), 30)),
    "steel": dict(weapon="Melee_Longsword", play="wait15 STEEL@6,0 wait45", crowd="2.8,-.5,Melee_Gladius;5.,.9,none;7.4,-.3,Melee_Mace;5.6,-2.4,Melee_Gladius;2.4,-3.2,none", cam=((4.2, 8.6, 4.2), (4.2, 0.1, .5), 28)),
    "flurry": dict(give=2, weapon="Melee_Longsword", play="wait12 FLURRY@4,0 wait30", crowd="1.9,0,none", cam=((1.9, 5.2, 1.5), (1.5, 0, .95), 30)),
    "chase": dict(give=1, weapon="none", play="wait12 FLURRY@4,0 wait30", foe="walkB walkB walkB walkB walkB", gap=1.9, crowd="-9,9,none", cam=((2.6, 5.9, 1.6), (2.3, 0, .95), 32)),
    "guard": dict(weapon="Melee_Longsword", play="wait15 GUARD@6,0 wait45", crowd="6.5,0,none", shots="24,20,1.5,Bullet_AssaultRifle;30,20,1.5,Bullet_AssaultRifle;36,20,1.5,Bullet_AssaultRifle;44,20,-2,Bullet_AssaultRifle;50,20,-2,Bullet_AssaultRifle", cam=((3.4, 3.3, 1.5), (.35, 0, 1.0), 32)),
}
WHO = ("man", "tallman", "bigman", "tallman", "bigman", "tallman", "bigman")


def art_poses(rows, F, marks, foe=0, guards=False):
    """A flurry's last kick at its height and the arms behind a guard: the game's own code (CastMotion.cpp), where the anim instance lays them on."""
    sys.path.insert(0, HERE + "/../spellfx"); import casting; per = FPS // 30; struck = [m[0] * per for m in marks if m[1] in ("guarded", "burst")]
    for k, f in enumerate(F):
        if not any(r[k][20] for r in rows) and k != foe: continue
        c = casting.Cast(f.b.b)
        for g, o in enumerate(f.out):
            i = g // per; r, q = rows[min(i + 1, len(rows) - 1)][k], rows[i][k]; u = (g % per + 1) / per; w = o["w"] / np.linalg.norm(o["w"]); axes = np.array([w[0], -w[1], 0, -w[1], -w[0], 0, 0, 0, 1.])
            share = q[22] * (1 - u) + r[22] * u; D, X = o["D"], o["X"]
            def back(P): return np.transpose(P[:, 3:].reshape(-1, 3, 3), (0, 2, 1)).copy(), P[:, :3].copy()
            if share > .001: D, X = back(c.kick(D, X, r[18], share, axes))
            if k == foe and foe:  # arms up under the blows (UMartialSubsystem::DrawCover)
                s_ = min([g - m[0] * per for m in marks if m[1] in ("punch", "kick", "highkick") and m[0] * per <= g] or [999]) / FPS
                c.step(1 / FPS, kind=24, on=int(1 < rows[min(i + 1, len(rows) - 1)][0][20] < 4), power=0 if rows[min(i + 1, len(rows) - 1)][0][18] > 0 else 1, swing=max(0, 1 - s_ / .25)); D, X = back(c.apply(D, X, axes)); o["D"], o["X"] = D, X; continue
            on = guards and r[21] > 0 and r[20] < 4; since = min([g - h for h in struck if h <= g] or [999]) / FPS
            c.step(1 / FPS, kind=23, on=int(on), power=1 - r[21] / 100, swing=max(0, 1 - since / .35)); D, X = back(c.apply(D, X, axes)); o["D"], o["X"] = D, X


def give_way(F, rows, foe):
    """Each body out of itself, and whoever a flurry is for out of the one at them (ASimPawnActor::UpdateUnclip): arms flung forward go round them."""
    sys.path.insert(0, HERE + "/../clipping"); from rule import person; per = FPS // 30; S = [person(F[k].b.b) for k in (0, foe)]; seen = []
    for g in range(len(F[0].out)):
        q = rows[min(g // per + 1, len(rows) - 1)][0]; o, v = F[0].out[g], F[foe].out[g]; P, V = (s.pose(np.ascontiguousarray(x["D"]), x["X"]) for s, x in zip(S, (o, v)))
        P, _ = S[0].step(P, dt=1 / FPS); T = S[0].tubes(P); on = q[20] > 0; W, _ = S[1].step(V, *((T, 1.) if on else ()), dt=1 / FPS); deep, mine, his = S[1].clip(W, T); NAME = list(I); seen.append((100 * S[1].clip(V, T)[0], 100 * deep, g / FPS, "" if deep < .02 else " in ".join(NAME[S[1].bone[n]] if n < len(S[1].bone) else "their " + NAME[S[0].bone[n - len(S[1].bone)]] for n in (mine, his) if n >= 0)))
        o["D"], o["X"] = S[0].back(P); v["D"], v["X"] = S[1].back(W)
    print("   into each other, cm: before", round(max(x[0] for x in seen), 1), "after", round(max(x[1] for x in seen), 1), "at", "; ".join(f"{t:.2f} {b:.0f} {a:.0f} {n}" for b, a, t, n in seen if a > 2))


def pose(name):
    s = SCENES[name]; os.makedirs(OUT, exist_ok=True); path = f"{OUT}/{name}.json"
    subprocess.run([DUEL, "--weapon", s["weapon"], "--foe-weapon", "none", *(["--foe-play", s["foe"], "--gap", str(s["gap"])] if "foe" in s else ["--no-foe"]), *(["--shots", s["shots"]] if "shots" in s else []), "--still", "--play", s["play"], "--crowd", s["crowd"], "--out", path, "--data", os.environ.get("DUEL_DATA", REPO + "/data")] + (["--wall", s["wall"]] if "wall" in s else []) + (["--loose", s["loose"]] if "loose" in s else []), check=True)
    j, F = run(path, who=WHO); rows = j["steps"]; per = FPS // 30; keep = [k for k in range(len(F)) if k != 1 or "foe" in s]; art_poses(rows, F, j["marks"], s.get("give", 0), "GUARD" in s["play"])
    if s.get("give"): give_way(F, rows, s["give"])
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
    pickle.dump(dict(frames=out, weapons=[j["weapons"][k] for k in keep], who=[WHO[k] for k in keep], free=[[rows[i][k][19] for i in range(len(rows))] for k in keep], guard=[r[0][21] / 100 for r in rows], ways=[r[0][2:4] for r in rows], phases=[r[0][20] for r in rows], hips=[X[I["pelvis"]] for D, X in out[0]], ball=(.9 + GUARD_HIGH, .9 + GUARD_SPARE), shots=[[rows[0][0][0] + float(g.split(",")[1]), -rows[0][0][1] - float(g.split(",")[2])] for g in s.get("shots", "").split(";") if g], marks=j["marks"], wall=j["wall"], goods=j.get("goods"), kinds=[g.split(",")[2] for g in s.get("loose", "").split(";") if g], fast=fast, tip=tip, start=rows[0][0][:2]), open(f"{OUT}/{name}.pkl", "wb"))
    print("   fastest", round(fast.max(), 1), "m/s, the blade", round(tip.max(), 1))


def draw():
    import argparse, bpy, rend as R
    from mathutils import Matrix, Quaternion, Vector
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
    # What lies about: billets of steel, logs, bundles of cloth, where the sim has them.
    luck = np.random.default_rng(7); per = FPS // 30; kinds = S.get("kinds") or []; goods = []; mats = {"Steel": metal("billet", (.42, .43, .45), .45), "WoodLog": tex("wood_floor_deck", .8), "Cloth": R.flat("cloth", (.35, .10, .08), .95)}
    for q, kind in enumerate(kinds):
        if kind == "WoodLog": bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=.075, depth=.62, rotation=(0, math.pi / 2, 0)); size = .075
        else: bpy.ops.mesh.primitive_cube_add(size=1, scale=(.30, .16, .07) if kind == "Steel" else (.26, .2, .1)); size = .035 if kind == "Steel" else .05
        o = bpy.context.object; bpy.ops.object.transform_apply(rotation=True, scale=True); b = o.modifiers.new("edge", "BEVEL"); b.width = .012 if kind != "Cloth" else .035; b.segments = 3; o.data.materials.append(mats[kind]); goods.append((o, size, luck.uniform(0, 3)))
    def good(q, u):
        w = min(u, n - 1) / per; i = int(w); g = S["goods"]; a_, b_ = g[min(i, len(g) - 1)][q], g[min(i + 1, len(g) - 1)][q]; f = w - i; size, yaw = goods[q][1:]
        def mat(r):
            if len(r) > 3: turn = Quaternion((r[3], r[4], -r[5], -r[6])); z = max(size, r[2])
            else:
                late = next((x[q] for x in reversed(g[:i + 1]) if len(x[q]) > 3), None); turn = Quaternion((late[3], late[4], -late[5], -late[6])) if late else Quaternion((1, 0, 0, 0)); z = size
                if late: turn = Quaternion((0, 0, 1), turn.to_euler().z)     # come to rest: flat
            return Vector((r[0], -r[1], z)), turn @ Quaternion((0, 0, 1), yaw)
        (p0, q0), (p1, q1) = mat(a_), mat(b_); return Matrix.LocRotScale(p0.lerp(p1, f), q0.slerp(q1, f), None)
    # The air: dust it lifts, as soft cards turned to the eye; and round a landing a ring in which the light bends. Ours, near the game's.
    puffs = []; land = next((m for m in S["marks"] if m[1] == "land"), None); hero = [X[I["pelvis"]] for D, X in S["frames"][0]]; dashes = "DASH" in s.get("play", ""); whirls = "WHIRL" in s.get("play", "")
    def front(t): return 7. / .6 * (1 - math.exp(-24 * .6 * t / 7.))     # SurgeFront.h with the leap's numbers
    if dashes or "STEEL" in s.get("play", ""):
        for i in range(1, n):
            v = (hero[i] - hero[i - 1]) * FPS; sp = math.hypot(v[0], v[1])
            if sp > 7:
                for side in (-1, 1): d = v / sp; puffs.append((i / FPS, np.array([hero[i][0], hero[i][1], .08]) - d * .2 + side * np.array([-d[1], d[0], 0]) * .15, d * 1.6 + side * np.array([-d[1], d[0], 0]) * luck.uniform(1.2, 2.6) + [0, 0, luck.uniform(.1, .5)], luck.uniform(.5, .9), .16, luck.uniform(.45, .8), .6))
    if land:
        for j in range(110): a_ = 2 * math.pi * (j + luck.uniform(-.9, .9)) / 55; d = np.array([math.cos(a_), math.sin(a_), 0]); far = j % 2; puffs.append((land[0] / 30, np.array([land[2], -land[3], .1]) + d * .4, d * (luck.uniform(15, 19) if far else luck.uniform(7, 14)) + [0, 0, luck.uniform(.2, .7)], luck.uniform(.7, 1.1), .25, luck.uniform(.45, .95), .5))
    if whirls:
        for i in range(1, n, 3):
            if S["tip"][i] > 9: a_ = luck.uniform(0, 2 * math.pi); d = np.array([math.cos(a_), math.sin(a_), 0]); puffs.append((i / FPS, np.array([hero[i][0], hero[i][1], .06]) + d * .5, d * 1.5 + np.array([d[1], -d[0], 0]) * 2 + [0, 0, .2], .6, .12, .55, .3))
    dm = bpy.data.materials.new("dust"); dm.use_nodes = True; nt = dm.node_tree; nt.nodes.clear(); N = nt.nodes.new; L_ = nt.links.new
    co, oi, ns, gr, mp, sb, mu, mu2, tr, df, mx, out = (N("ShaderNode" + x) for x in ("TexCoord", "ObjectInfo", "TexNoise", "TexGradient", "Mapping", "Math", "Math", "Math", "BsdfTransparent", "BsdfDiffuse", "MixShader", "OutputMaterial"))
    gr.gradient_type = "SPHERICAL"; ns.noise_dimensions = "4D"; ns.inputs["Scale"].default_value = 1.6; ns.inputs["Detail"].default_value = 4; df.inputs["Color"].default_value = (.50, .43, .34, 1); L_(co.outputs["Object"], gr.inputs[0]); L_(co.outputs["Object"], ns.inputs["Vector"]); L_(oi.outputs["Random"], mp.inputs["Location"])
    rs = N("ShaderNodeMath"); rs.operation = "MULTIPLY"; rs.inputs[1].default_value = 40; L_(oi.outputs["Random"], rs.inputs[0]); L_(rs.outputs[0], ns.inputs["W"]); sb.operation = "MULTIPLY"; L_(gr.outputs["Fac"], sb.inputs[0]); ct = N("ShaderNodeMapRange"); ct.inputs["From Min"].default_value = .38; ct.inputs["From Max"].default_value = .72; L_(ns.outputs["Fac"], ct.inputs["Value"]); L_(ct.outputs["Result"], sb.inputs[1]); mu.operation = "MULTIPLY"; mu.inputs[1].default_value = 3.6; L_(sb.outputs[0], mu.inputs[0]); mu2.operation = "MULTIPLY"; L_(mu.outputs[0], mu2.inputs[0]); L_(oi.outputs["Alpha"], mu2.inputs[1])
    L_(mu2.outputs[0], mx.inputs[0]); L_(tr.outputs[0], mx.inputs[1]); L_(df.outputs[0], mx.inputs[2]); L_(mx.outputs[0], out.inputs["Surface"]); card = bpy.data.meshes.new("card"); card.from_pydata([(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)], [], [(0, 1, 2, 3)]); card.materials.append(dm); cards = []
    for p in puffs: o = bpy.data.objects.new("puff", card); sc.collection.objects.link(o); o.visible_shadow = False; o.hide_render = True; cards.append(o)
    sc.cycles.transparent_max_bounces = 200; sc.cycles.max_bounces = max(sc.cycles.max_bounces, 8)
    def air(t):
        eye = sc.camera.matrix_world.to_quaternion()
        for (t0, p, v, life, r0, r1, al), o in zip(puffs, cards):
            e = (t - t0) / life; o.hide_render = not 0 <= e < 1
            if o.hide_render: continue
            drag = (1 - math.exp(-3.2 * e * life)) / 3.2; w = p + v * drag; r = r0 + (r1 - r0) * math.sqrt(e); o.location = (w[0], w[1], max(w[2], .72 * r)); o.rotation_mode = "QUATERNION"; o.rotation_quaternion = eye; o.scale = (r, r, r); o.color = (1, 1, 1, al * min(1, 12 * e) * (1 - e) ** 1.3)
    def bend(t, path):
        """The front of the wave: the light bends where the air is pressed. The picture is shifted there."""
        e = t - land[0] / 30 if land else -1; f = front(max(e, 0)); k_ = 1 - f / 7.
        if e <= 0 or k_ < .03: return
        import bpy_extras; from PIL import Image
        P = np.asarray(Image.open(path).convert("RGB")).astype(float); h_, w_ = P.shape[:2]; M = np.array(sc.camera.matrix_world); fr = [np.array(v) for v in sc.camera.data.view_frame(scene=sc)]; tr_, br_, bl_, tl_ = fr
        x_, y_ = np.meshgrid((np.arange(w_) + .5) / w_, (np.arange(h_) + .5) / h_); way = (tl_ + (tr_ - tl_) * x_[..., None] + (bl_ - tl_) * y_[..., None]) @ M[:3, :3].T; eye = M[:3, 3]; q = (.35 - eye[2]) / np.where(way[..., 2] < -1e-3, way[..., 2], -1e-3); g_ = eye[None, None, :2] + way[..., :2] * q[..., None] - np.array([land[2], -land[3]]); rad = np.hypot(g_[..., 0], g_[..., 1])
        z_ = (rad - f) / .42; push = -np.exp(-z_ * z_ / 2) * z_ * 1.65 * (11 * k_ ** .7 + 2) * w_ / 960 * (way[..., 2] < -1e-3); gy, gx = np.gradient(rad); l_ = np.maximum(1e-9, np.hypot(gx, gy)); sx, sy = np.clip(np.arange(w_)[None] + push * gx / l_, 0, w_ - 1.001), np.clip(np.arange(h_)[:, None] + push * gy / l_, 0, h_ - 1.001); x0_, y0_ = sx.astype(int), sy.astype(int); fx, fy = (sx - x0_)[..., None], (sy - y0_)[..., None]
        P = (P[y0_, x0_] * (1 - fx) + P[y0_, x0_ + 1] * fx) * (1 - fy) + (P[y0_ + 1, x0_] * (1 - fx) + P[y0_ + 1, x0_ + 1] * fx) * fy; P *= (1 + .16 * k_ * np.exp(-z_ * z_ / 2) * (way[..., 2] < -1e-3))[..., None]; Image.fromarray(np.clip(P, 0, 255).astype("u1")).save(path, quality=93)
    when = [float(x) for x in a.at.split(",")] if a.at else [i / a.fps for i in range(int(n / FPS * a.fps))]
    c = eval(a.cam) if a.cam else s["cam"]; R.cam(at(c[0]), at(c[1]), c[2]); pi, pn = map(int, a.part.split("/"))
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
    def deep(t, path, step=3):
        """How far off what is seen is, for wall.py."""
        if "GUARD" not in s["play"]: return
        dg = bpy.context.evaluated_depsgraph_get(); M = np.array(sc.camera.matrix_world.to_3x3()); eye = sc.camera.location.copy(); lens = 18. / sc.camera.data.lens; d = np.full((H // step, W // step), 1e9, "f4")
        for y in range(H // step):
            for x in range(W // step):
                r = Vector(M @ np.array([((x + .5) * step / W * 2 - 1) * lens, (1 - (y + .5) * step / H * 2) * H / W * lens, -1.])).normalized(); ok, hit, *_ = sc.ray_cast(dg, eye, r)
                if ok: d[y, x] = (hit - eye).length
        np.savez(path, t=t, depth=d, eye=np.array(eye), turn=M, lens=lens)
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
            for m in arms[q]: m.hide_render = m.hide_viewport = bool(S["free"][q][min(int(u / (FPS // 30)), len(S["free"][q]) - 1)])  # sheathed for a move of bare hands
            if arms[q]:
                M0, M1 = held(q, u0), held(q, u1)
                for m in arms[q]: moved(m, M0, M1)
        for o, p, g0, v, spin in boards:
            if g0 is None:
                if was is None: o.location = p
                continue
            (q0, r0), (q1, r1) = board(p, g0, v, spin, u0), board(p, g0, v, spin, u1); s0 = Matrix.Diagonal((1, 1, .5, 1))
            moved(o, Matrix.Translation(q0) @ Euler(r0).to_matrix().to_4x4() @ s0, Matrix.Translation(q1) @ Euler(r1).to_matrix().to_4x4() @ s0)
        for q in range(len(goods)): moved(goods[q][0], good(q, u0), good(q, u1))
        was = k; sc.frame_set(1); air(t); bpy.context.view_layer.update(); R.shot(f"{a.out}/{k:04d}.jpg"); bend(t, f"{a.out}/{k:04d}.jpg"); deep(t, f"{a.out}/{k:04d}.npz")
    print("FILMED", len(when))


if __name__ == "__main__":
    if "--" in sys.argv: draw()
    else:
        for name in sys.argv[2:]: pose(name)
