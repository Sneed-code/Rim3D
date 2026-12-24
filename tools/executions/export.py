"""The executions made ready for the game (docs/design/executions.md).

    python3 tools/executions/export.py            the data: rules, clips' lengths, art lists; and every clip as .npz
    blender -b -P tools/executions/export.py -- <a cleaned clip's .fbx> <out folder>     the clips as .fbx, from those .npz

Each body is taken out of the pair's frame into its own: it stands on its own spot looking its own way (the sim moves that spot,
ExecutionMoves.json), so nothing jumps when a move begins, ends or is broken off. The weapon's path and whatever touches the other's body
(a blade, a fist in the hair, a hand on the collar) are found from the motion itself and go to ExecutionTracks.json; ExecutionFit.h
carries them over to bodies and weapons of any size."""
import json, multiprocessing, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.normpath(HERE + "/../.."); sys.path.insert(0, HERE)
WORK = os.environ.get("EXECUTION_WORK", "/root/work/executions")
UP = 1.2          # the clips' people are 1.5 m tall, the sim's 1.80
RATE = 15         # rows of the tracks a second
BONES = ["Hips", "Spine1", "Spine2", "Neck", "Head", "LeftArm", "RightArm", "LeftForeArm", "RightForeArm", "LeftUpLeg", "RightUpLeg", "LeftHand", "RightHand", "LeftFoot", "RightFoot"]
KILLS = {"SlashQuick": "throat", "SlashLong": "sever", "TwoSlashQuick": "stab", "TwoSlashLong": "sever", "BluntQuick": "crack", "BluntLong": "crush", "TwoBluntQuick": "crush", "TwoBluntLong": "crush", "SpearQuick": "stab",
         "SpearLong": "pull", "AxeQuick": "chop", "AxeLong": "sever", "TwoAxeQuick": "chop", "TwoAxeLong": "sever", "FistQuick": "snap", "FistLong": "last_punch", "PistolQuick": "shot", "PistolLong": "shot", "GunQuick": "shot", "GunLong": "shot"}


def fbx(template, out):
    import bpy
    from mathutils import Matrix, Vector
    for f in sorted(os.listdir(WORK)):
        if not f.endswith(".npz"): continue
        n = f[:-4]; z = np.load(f"{WORK}/{f}"); names = [str(x) for x in z["names"]]; at = {b: i for i, b in enumerate(names)}
        bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=template, use_anim=False)
        arm = next(o for o in bpy.data.objects if o.type == "ARMATURE"); arm.animation_data_clear(); arm.name = "Armature"
        sc = bpy.context.scene; sc.render.fps = 30; sc.frame_start, sc.frame_end = 0, len(z["R"]) - 1; Wi = arm.matrix_world.inverted(); wr = arm.matrix_world.to_3x3().normalized()
        bones = [b for b in arm.pose.bones if b.name.split(":")[-1] in at]; rest = {b.name: b.bone.matrix_local.to_3x3() for b in arm.pose.bones}; last = {}
        for b in arm.pose.bones: b.rotation_mode = "QUATERNION"
        act = bpy.data.actions.new(n); arm.animation_data_create().action = act
        for q in range(len(z["R"])):
            done = {}
            for b in bones:
                i = at[b.name.split(":")[-1]]; pose = wr.inverted() @ Matrix(z["R"][q][i].tolist()); done[b.name] = pose
                p = b.parent; up = done.get(p.name) if p else None
                if p and up is None: up = rest[p.name]
                local = rest[b.name].inverted() @ (rest[p.name] @ up.inverted() @ pose if p else pose); r = local.to_quaternion()
                if b.name in last and r.dot(last[b.name]) < 0: r.negate()
                last[b.name] = r; b.rotation_quaternion = r; b.keyframe_insert("rotation_quaternion", frame=q)
                if not p: b.location = rest[b.name].inverted() @ (Wi @ Vector(z["P"][q][i].tolist()) - b.bone.head_local); b.keyframe_insert("location", frame=q)
        os.makedirs(f"{out}/{n}", exist_ok=True); bpy.ops.object.select_all(action="SELECT")
        bpy.ops.export_scene.fbx(filepath=f"{out}/{n}/{n}.fbx", use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False, bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0)
        print("FBX", n, len(z["R"]), flush=True)


def thin(rows, near):
    """Only the keys a straight line between its neighbours doesn't already give."""
    keep = [0]
    while keep[-1] < len(rows) - 1:
        a = keep[-1]; b = a + 1
        while b + 1 < len(rows):
            c = b + 1; u = np.array([(r[0] - rows[a][0]) / (rows[c][0] - rows[a][0]) for r in rows[a + 1:c]])[:, None]; line = rows[a] + (rows[c] - rows[a]) * u
            if (np.abs(line - rows[a + 1:c]) > near).any(): break
            b = c
        keep.append(b)
    return rows[keep]


JOB = None


def run_job(i): return JOB(i)


def data():
    import moves
    from actor import J, NAMES, RAD, RADIUS, SIDE, SOLID, FPS, keyed, rotz, unit
    from rig import write
    os.makedirs(WORK, exist_ok=True); flat = lambda a, d=3: [round(float(x), d) + 0. for x in np.asarray(a).ravel()]

    def own_frame(who, T, name, takes):
        """Its spot over time in the pair's frame (rows t, x, y, turn), and the clip about that spot."""
        n = len(who.D); ts = np.arange(n) / FPS; root = np.array([[t, *keyed(who.root, t)] for t in ts]); lean = who.lean; root[:, 1:3] += lean[:, :2]
        root = thin(root, np.array([1, .004, .004, .6])); at = np.stack([np.interp(ts, root[:, 0], root[:, k]) for k in (1, 2, 3)], 1); Ds, Xs = [], []
        for D, X, (x, y, a) in zip(who.D, who.X, at): R = rotz(-a); Ds.append(np.array([R @ d for d in D])); Xs.append((X - [x, y, 0]) @ R.T)
        write(f"{WORK}/{name}.npz", Ds, Xs); takes.append((name, (n - 1) / FPS, False)); return root

    def one(f):
        rules, tracks, takes, motions = [], [], [], []
        m = f(); hauls = m["name"].startswith(("Grab", "Drag")); n, T, K, V = m["name"], m["seconds"], m["killer"], m["victim"]; k, v = own_frame(K, T, "Exec" + n, takes), own_frame(V, T, "Exec" + n + "Victim", takes)
        # Seen towards the victim's head (+x): ahead x, right -y; a body's turn: 0 looks along -y, which is to the right.
        side = lambda r: np.array([[t, x * UP, -y * UP, 90 - a] for t, x, y, a in r]); L, back = moves.LEN[m["kind"]], moves.BACK[m["kind"]]
        kills = KILLS.get(n); beats = [dict(at=round(t, 3), cue=c, **({"kill": True} if c == kills else {}), **({"sever": True} if c == "sever" or (n, c) == ("TwoBluntLong", "crush") else {})) for t, c in m["events"]]
        rows = np.arange(0, T + 1e-6, 1 / RATE); near = np.arange(0, T, 1 / FPS); room = set(); path = []
        armed = m["kind"] != "Fist"; touch = {"weapon": [], "left": [], "right": []}
        for t in rows:
            q = min(int(round(t * FPS)), len(K.X) - 1); VX = V.X[q]
            tubes = [(i, VX[i], VX[[c for c in SOLID if c != i and PARENT(c) == i][0]] if [c for c in SOLID if c != i and PARENT(c) == i] else VX[i] + (V.D[q][i] @ [0, 0, .14] if NAMES[i] == "Head" else 0)) for i in SOLID if any(NAMES[i] == b for b in BONES)]
            def closest(p):  # the victim's bone whose skin is nearest a point
                best = (9., None)
                for i, a, b in tubes:
                    u = np.clip((p - a) @ (b - a) / max(1e-9, (b - a) @ (b - a)), 0, 1); d = np.linalg.norm(p - a - (b - a) * u) - RAD[i]; best = min(best, (d, NAMES[i]), key=lambda x: x[0])
                return best
            for what, S in (("left", "Left"), ("right", "Right")):
                w = K.X[q][J[S + "Hand"]]; c = K.X[q][J[S + "HandMiddle1"]]; d, b = closest(c); d = min(d, closest(w)[0]); touch[what].append((t, d, b, w, 0.))
            if armed:
                g, way = K.W[q]; path.append([t, *(np.array([g[0], -g[1], g[2]]) * UP), way[0], -way[1], way[2], keyed(K.two, t)[0]]); D = [(closest(g + way * L * u), u) for u in np.linspace(.35, 1, 14)]; (d, b), u = min(D, key=lambda x: x[0][0]); touch["weapon"].append((t, d, b, g + way * L * u, u))
                for u in (0, .5, 1):
                    p = g + way * (L * u) if u else g - way * back
                    if .05 < p[2] < 1.9 / UP: room.add((round(p[0] * UP * 4) / 4, round(-p[1] * UP * 4) / 4))
        out = {"name": n, "kind": m["kind"], "reach": round(L * UP, 3), "path": flat(path)}
        for what, rowsw in touch.items():
            if not rowsw: continue
            gun = m["kind"] in ("Pistol", "Gun"); d = np.array([r[1] for r in rowsw]); on = np.array([1. if x < (.045 if what == "weapon" else .06) else 0. for x in d])
            if what == "right" and armed or gun and what == "weapon": on[:] = 0
            if hauls: on[:] = 1
            if not on.any(): continue
            w = np.convolve(np.pad(on, 3, "edge"), np.array([.1, .2, .4, .2, .1]), "valid")[1:-1]; w = np.maximum(w, on); b = None; got = []
            order = [i for i in range(len(rowsw)) if on[i]]
            for i, (t, _, _, p, u) in enumerate(rowsw):
                if w[i] < .02: continue
                b = rowsw[min(order, key=lambda j: abs(j - i))][2]; q = min(int(round(t * FPS)), len(V.X) - 1); o = p - V.X[q][J[b]]; got.append([t, BONES.index(b), w[i], *(np.array([o[0], -o[1], o[2]]) * UP), u])
            out[what] = flat(got)
        tracks.append(out)
        if hauls: takes[-2:] = [(a, b, True) for a, b, _ in takes[-2:]]; motions.append({"defName": "Exec" + n, "order": 1, "when": "execution", "apart": 1.0, "clip": "Exec" + n, "partner": "Exec" + n + "Victim", "fadeIn": .35, "fadeOut": .3}); return rules, tracks, takes, motions
        rules.append({"name": n, "motion": "Exec" + n, "seconds": T, "killer": flat(side(k)), "victim": flat(side(v)), "beats": beats, "room": flat(sorted(room), 2)})
        motions.append({"defName": "Exec" + n, "order": 1, "when": "execution", "apart": 1.0, "clip": "Exec" + n, "partner": "Exec" + n + "Victim", "once": True, "fadeIn": .25, "fadeOut": .35}); print(n, len(path), {q: len(out.get(q, [])) // 7 for q in touch}, len(rules[-1]["room"]) // 2, flush=True)
        return rules, tracks, takes, motions

    global JOB
    ways = moves.ALL + [lambda a=a: moves.drag(*a) for a in moves.DRAGS]; JOB = lambda i: one(ways[i])
    # Forked: every worker already holds the takes. The slowest moves first.
    with multiprocessing.get_context("fork").Pool(int(os.environ.get("THREADS", 4))) as pool: got = pool.map(run_job, range(len(ways)), chunksize=1)
    rules, tracks, takes, motions = ([x for g in got for x in g[k]] for k in range(4))
    dump = lambda p, o: open(f"{REPO}/{p}", "w", newline="\n").write("[\n" + ",\n".join(" " + json.dumps(x, separators=(", ", ": ")) for x in o) + "\n]\n")
    dump("data/defs/Rules/ExecutionMoves.json", [{"defName": "ExecutionMoves", "source": "ours", "note": "Written by tools/executions/export.py, never by hand.", "moves": rules}])
    dump("data/defs/Rules/ExecutionTracks.json", [{"defName": "ExecutionTracks", "source": "ours", "note": "Written by tools/executions/export.py, never by hand. Only drawing reads it (ExecutionFit.h).", "bones": BONES, "tracks": tracks}])
    dump("data/defs/Motions/Executions.json", [{**m, "note": "An execution (docs/design/executions.md), written by tools/executions/export.py."} for m in motions])
    dump("data/defs/MotionTakes/Executions.json", [{"defName": n, "seconds": round(s, 4), "loop": l} for n, s, l in takes])
    p = f"{REPO}/assets/animations.json"; text = open(p, encoding="utf-8").read(); a = json.loads(text); have = {c["name"] for c in a["clips"]}; print("not yet in animations.json:", [n for n, *_ in takes if n not in have])


if "--" in sys.argv: fbx(*sys.argv[sys.argv.index("--") + 1:][:2])
else:
    import rig
    PARENT = lambda i: rig.PAR[i]
    data()
