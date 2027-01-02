"""A close look at one man's or woman's eyes and skin without Unreal: the game's own shapes, eye shader text (eye_preview.py), eye pieces, lashes, brows and skin sheets, drawn by
Blender's Cycles with our own light and the game's picture curve. A PREVIEW: the light and the skin's inner glow are Blender's, so the last word is the game's own picture.

    python3 tools/makehuman/face_preview.py <work folder> <MakeHuman data> f|m [seed=7] [yaw=18] [px=1500] [s=64] [old] [light=side] [lash=]
Work folder: eye/ (eye_sheet.py, lash_cards.py picture), Creator*.npz (the game's bodies), skin_ and trunk_<f|m>_*.png (skin_preview.py), brow_<f|m>.raw"""
import gzip
import json
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.join(HERE, "..", "..")
sys.path.insert(0, HERE)
EYES = {"f": dict(Colour=(0.115, 0.135, 0.050)), "m": dict(Colour=(0.085, 0.13, 0.19))}
LASH = {"f": 1.0, "m": 0.72}
HAIR = {"f": (0.030, 0.017, 0.010), "m": (0.024, 0.015, 0.010)}


def target(path, n):
    """A MakeHuman shape file, in metres."""
    import mh_builds
    d = np.zeros((n, 3))
    with (gzip.open if path.endswith(".gz") else open)(path, "rt") as f:
        for line in f:
            if line[0] != "#":
                i, *v = line.split()
                d[int(i)] = [float(x) for x in v]
    return mh_builds.metres(d)


def worn(folder, name, p, plain):
    """MakeHuman clothes laid on a body: points, faces, texture places per corner."""
    import eye_pieces as EP
    v, t, f, ft = [], [], [], []
    for line in open(os.path.join(folder, name + ".obj")):
        q = line.split()
        if q[:1] == ["v"]:
            v.append([float(x) for x in q[1:4]])
        elif q[:1] == ["vt"]:
            t.append([float(x) for x in q[1:3]])
        elif q[:1] == ["f"]:
            f.append([int(x.split("/")[0]) - 1 for x in q[1:]])
            ft.append([int(x.split("/")[1]) - 1 for x in q[1:]])
    rows = open(os.path.join(folder, name + ".mhclo")).read().split("verts 0\n", 1)[1].splitlines()
    rows = [r.split() for r in rows if len(r.split()) in (1, 9)]
    ids = np.array([[int(x) for x in (r[:3] if len(r) == 9 else r * 3)] for r in rows])
    w = np.array([[float(x) for x in r[3:6]] if len(r) == 9 else [1, 0, 0] for r in rows])
    o = np.array([[float(x) for x in r[6:9]] if len(r) == 9 else [0, 0, 0] for r in rows]) / 10
    o = np.c_[o[:, 0], -o[:, 2], o[:, 1]]
    return (p[ids] * w[..., None]).sum(1) + o * EP.size(p, plain), f, np.array([t[j] for q in ft for j in q])


def main(work, data, sex, opt):
    import cv2
    import eye_bake as EB
    import eye_preview as PV
    import eye_turn as ET
    import mh_builds
    import mh_eyes
    import skin_preview
    g = lambda k, d: next((type(d)(a[len(k) + 1:]) for a in opt if a.startswith(k + "=")), d)
    old = "old" in opt
    human = mh_builds.Human(data)
    base = {s: mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[s])) for s in "fm"}
    n = len(base["f"])
    rng = np.random.default_rng(g("seed", 7))
    p = base[sex].copy()
    who = g("who", "")        # one of the game's own faces (Rules/RealFaces.json) by name; presets.json: its 24 ways, written by the game's code (RealFaces.h)
    ways = json.load(open(os.path.join(work, "presets.json")))[sex][who] if who else np.clip(rng.normal(0, 0.55, 24), -1, 1)
    for way in range(24):
        p += target(os.path.join(REPO, "assets", "people_faces", "%02d.target.gz" % way), n) * ways[way]
    if who:
        rules = json.load(open(os.path.join(REPO, "data", "defs", "Rules", "RealFaces.json")))[0][{"f": "women", "m": "men"}[sex]]["sliders"]
        for more in filter(None, g("more", "").split(",")):
            rules[more.split(":")[0]] = rules.get(more.split(":")[0], 0) + float(more.split(":")[1])
        shapes = json.load(open(os.path.join(HERE, "creator.json")))["bases"]["fm".index(sex)]["morphs"]
        for key, much in rules.items():
            for name, share in shapes["Shape" + key[4:] + ("Hi" if much > 0 else "Lo")]["targets"].items():
                p += mh_builds.metres(human.target(name, share * abs(much)))
    if not old:
        p += target(os.path.join(REPO, "assets", "mh_races", sex + "_human_eyes.target.gz"), n)
    # The eyes to one side: gaze=<degrees to the person's right>,<up>; the lids go along as BodyLife has them (lidDown, lidUp); wide=, squint=, shut= by hand.
    turn, lift = (float(x) for x in g("gaze", "0,0").split(","))
    lids = dict(eyeBlink=max(g("shut", 0.0), 0.52 * min(max(-lift, 0) / 21, 1)), eyeWide=max(g("open", 0.0), 0.55 * min(max(lift, 0) / 20, 1)), eyeSquint=g("squint", 0.0))
    for shape, much in lids.items():
        for end in ("Left", "Right"):
            if much:
                p += target(os.path.join(REPO, "assets", "mh_faceshapes", shape + end + ".target"), n) * much
    seen = [mh_eyes.measure(p, mh_eyes.triangles(human), s) for s in (1, -1)]
    print("iris off the middle, mm:", [round(m["off"] * 1000, 2) if m else "shut" for m in seen])
    skin = mh_builds.SKIN
    f = np.array([a for a, b in zip(human.faces, human.uv_faces) if max(a) < skin and p[a][:, 2].min() > p[:skin, 2].max() - 0.36])
    fu = np.array([human.uv[b] for a, b in zip(human.faces, human.uv_faces) if max(a) < skin and p[a][:, 2].min() > p[:skin, 2].max() - 0.36]).reshape(-1, 2)
    # Cycles lets light fall right through a lid or a nostril's wall, which here are single sheets: less of it there, and shade inside the nose.
    near = np.minimum(*(np.linalg.norm(p[f.ravel()] - mh_eyes.ball(p, s)[0], axis=1) for s in (1, -1)))
    hole = np.hypot((fu[:, 0] - 0.8715) / 0.0040, (np.abs(1 - fu[:, 1] - 0.5166) - 0.0165) / 0.0050)
    thick = np.interp(near, [0.019, 0.030], [0.12, 1.0]) * np.interp(hole, [1.0, 2.6], [0.15, 1.0])
    thick *= np.interp(np.abs(p[f.ravel(), 0]), [0.066, 0.076], [1.0, 0.40]) if sex == "f" else np.interp(np.abs(p[f.ravel(), 0]), [0.072, 0.082], [1.0, 0.40])        # the ears
    out = dict(body_p=p[:skin], body_f=f, body_uv=fu, body_thick=thick, body_hole=np.interp(hole, [0.7, 1.5], [0.35, 1.0]))
    # --- eyes
    z = np.load(os.path.join(work, {"f": "CreatorFemale.npz", "m": "CreatorMale.npz"}[sex]), allow_pickle=True)
    mid = {s: mh_eyes.ball(p, s)[0] for s in (1, -1)}
    centre = (mid[1] + mid[-1]) / 2
    yaw, pitch = np.radians(g("yaw", 18.0)), np.radians(g("pitch", 2.0))
    to = np.array([np.sin(yaw) * np.cos(pitch), -np.cos(yaw) * np.cos(pitch), np.sin(pitch)])
    look = centre + np.array([0, 0.004, g("dz", -0.012)])
    cam = look + to * 1.1
    shell = EB.shell(z["eyes_co"], z["eyes_lv"], z["eyes_ls"], z["eyes_uv"])
    e = PV.Eye(os.path.join(work, "eye"))
    for s in (1, -1):
        q, faces, uv = shell[s]
        fit = np.linalg.lstsq(np.c_[2 * q, np.ones(len(q))], (q ** 2).sum(1), rcond=None)[0]        # the shell is a cap: its ball's middle, not its own
        c0 = fit[:3]
        q = q - c0 + mid[s]
        way = cam - mid[s]
        col, rough, open_, lean = e.bake(s, (way[0], -way[1], way[2]), (np.radians(turn), np.radians(lift), 0, 0), pixel=0.012, Seed=0.21 if sex == "f" else 0.64, Pupil=0.30, **({"Colour": tuple(float(x) for x in g("iris", "").split(","))} if g("iris", "") else EYES[sex]))
        d = (ET.look(raw(PV), s, np.radians(turn), np.radians(lift)) - ET.CENTRE[s]) / ET.IRIS_R
        r = np.hypot(d[..., 0], d[..., 1])
        dome = 0.075 * np.clip(1 - (r / 1.12) ** 2, 0, 1) ** 1.5
        out.update({f"eye{s}_p": q, f"eye{s}_f": np.array(faces), f"eye{s}_uv": uv, f"eye{s}_col": col, f"eye{s}_rough": rough, f"eye{s}_dome": dome.astype("f4"), f"eye{s}_iris": lean[..., 2]})
    # --- hair: a style of the game's, grown on this very head by the game's own scripts (kept in the work folder)
    style = g("hair", "")
    if style:
        names = [str(b) for b in z["bones"]]
        move = (mid[1] + mid[-1]) / 2 - np.mean([np.r_[0, z["eyes_co"][z["eyes_co"][:, 0] * s > 0].mean(0)[1:]] for s in (1, -1)], 0)
        head, neck = (z["bh"][names.index(b)] + move for b in ("head", "neck_01"))
        home = os.path.join(work, f"hair_{sex}{g('seed', 7)}{who}{g('more', '')}_{style}")
        if not os.path.exists(os.path.join(home, "out", style + ".abc")):
            os.makedirs(home, exist_ok=True)
            with open(os.path.join(home, "body.obj"), "w") as h:
                h.write("o body\n" + "".join("v %.6f %.6f %.6f\n" % tuple(v) for v in p[:skin]) + "".join("f " + " ".join(str(i + 1) for i in a) + "\n" for a in human.faces if max(a) < skin))
            json.dump(dict(head=head.tolist(), neck=neck.tolist()), open(os.path.join(home, "joints.json"), "w"))
            for tool, to in (("grow_hair.py", ["grown", "--no-hats"]), ("loosen_hair.py", ["grown", "out"])):
                to = [q if q[0] == "-" else os.path.join(home, q) for q in to]
                done = subprocess.run(["blender", "-b", "-noaudio", "--python-exit-code", "1", "--python", os.path.join(HERE, tool), "--", os.path.join(home, "body.obj"), *to, "--styles", style, "--joints", os.path.join(home, "joints.json")], capture_output=True, text=True)
                if done.returncode:
                    sys.exit(done.stdout[-2500:] + done.stderr[-2500:])
        out["head"] = head
        extra = dict(style=os.path.join(home, "out", style + ".abc"), under=os.path.join(home, "grown", style + "Under.abc"))
    else:
        extra = {}
    # --- pieces, lashes, brows
    for key, folder, name in (("pieces", "eye_pieces", "eyelash_pieces"), ("lash", "eye_lashes", "eyelash_life"), ("brow", "people_brows/" + {"f": "eyebrow001", "m": "eyebrow002"}[sex], {"f": "eyebrow001", "m": "eyebrow002"}[sex])):
        q, faces, uv = worn(os.path.join(REPO, "assets", *folder.split("/")), name, p, base["f"])
        out.update({key + "_p": q, key + "_f": np.array(faces), key + "_uv": uv})
    import eye_pieces as EP
    out["pieces_look"] = EP.look(out["pieces_uv"])
    b = np.fromfile(os.path.join(work, f"brow_{sex}.raw"), "u1").reshape(1024, 1024, 2)
    cv2.imwrite(os.path.join(work, f"brow_{sex}.png"), np.dstack([b[..., :1]] * 3 + [b[..., 1:]]))
    tag = f"{sex}{'_old' if old else ''}{g('tag', '')}"
    np.savez(os.path.join(work, f"scene_{tag}.npz"), **out)
    job = dict(scene=os.path.join(work, f"scene_{tag}.npz"), sex=sex, work=work, cam=cam.tolist(), look=look.tolist(), centre=centre.tolist(), px=g("px", 1500), py=g("py", 1000), wide=g("wide", 0.150),
               samples=g("s", 64), skip=g("skip", "none").split(","), micro=g("micro", 1.0), parts={k: v[0] for k, v in skin_preview.PARTS.items()}, shine=g("shine", 1.2), lash=g("lash", LASH[sex]), light=g("light", "window"), hair=[0.8 * float(x) for x in g("tone", "").split(",")] if g("tone", "") else HAIR[sex], out=os.path.join(work, f"raw_{tag}.png"), key=g("key", -42.0), tone=[float(x) for x in g("tone", {"f": "0.16,0.075,0.032", "m": "0.055,0.030,0.017"}[sex]).split(",")], **extra)
    path = os.path.join(work, f"job_{tag}.json")
    json.dump(job, open(path, "w"))
    done = subprocess.run(["blender", "-b", "--python-exit-code", "1", "-P", os.path.abspath(__file__), "--", path], capture_output=True, text=True)
    print("".join(x + "\n" for x in done.stdout.splitlines() if x.startswith("HAIR")), end="")
    if "RENDERED" not in done.stdout:
        sys.exit(done.stdout[-2500:] + done.stderr[-2500:])
    sys.path.insert(0, "/mnt/project-files/eae9vc/curve/tools/look")
    import make_curves as mc
    im = cv2.imread(job["out"], cv2.IMREAD_UNCHANGED)[..., 2::-1].astype(float) / 65535 * 2.0 * g("ex", 1.0)
    table = mc.table("natural")
    im = np.concatenate([mc.through_game(table, im[i:i + 200]) for i in range(0, len(im), 200)])
    cv2.imwrite(os.path.join(work, f"face_{tag}.png"), np.clip(im[..., ::-1] * 255, 0, 255))


def raw(PV):
    a = ((np.arange(PV.SIZE) + 0.5) / PV.SIZE * 2 - 1) * PV.SPAN
    x, y = np.meshgrid(a, a)
    return np.stack([x + PV.SHELL[0], y + PV.SHELL[1]], -1)


def person(job):
    """One person's skin, eyes, lashes, brows, hair and clothes, put into the scene that is open."""
    import bpy
    d, work, sex = np.load(job["scene"]), job["work"], job["sex"]
    s = bpy.context.scene

    def mesh(name, p, f, uv, smooth=True):
        me = bpy.data.meshes.new(name)
        me.from_pydata(np.asarray(p, float).tolist(), [], [tuple(int(i) for i in q) for q in f])
        me.uv_layers.new(name="uv").data.foreach_set("uv", np.asarray(uv, "f4").ravel())
        me.polygons.foreach_set("use_smooth", np.full(len(me.polygons), smooth))
        o = bpy.data.objects.new(name, me)
        s.collection.objects.link(o)
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        me.materials.append(m)
        return o, m.node_tree, m.node_tree.nodes["Principled BSDF"]

    def node(nt, kind, **k):
        a = nt.nodes.new("ShaderNode" + kind)
        for key, v in k.items():
            setattr(a, key, v)
        return a

    def file(nt, path, colour):
        a = node(nt, "TexImage")
        a.image = bpy.data.images.load(path)
        a.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
        a.interpolation, a.extension = "Cubic", "EXTEND"
        return a

    def held(nt, name, a):
        im = bpy.data.images.new(name, a.shape[1], a.shape[0], float_buffer=True)
        im.colorspace_settings.name = "Non-Color"
        a = np.repeat(a[..., None], 3, -1) if a.ndim == 2 else a
        im.pixels.foreach_set(np.dstack([a, np.ones(a.shape[:2], "f4")]).astype("f4").ravel())
        t = node(nt, "TexImage")
        t.image, t.extension, t.interpolation = im, "EXTEND", "Cubic"
        return t
    def skin(nt, b, part, u, v, wide, high):
        place = node(nt, "UVMap")
        m = node(nt, "Mapping")
        m.inputs["Location"].default_value = (-u / wide, -(1 - v - high) / high, 0)
        m.inputs["Scale"].default_value = (1 / wide, 1 / high, 1)
        nt.links.new(place.outputs[0], m.inputs[0])
        sheets = {k: file(nt, os.path.join(work, f"{part}_{sex}_{k}.png"), k == "colour") for k in ("colour", "rough", "normal", "micro")}
        for t in sheets.values():
            nt.links.new(m.outputs[0], t.inputs[0])
        split, join = node(nt, "SeparateColor"), node(nt, "CombineColor")
        turn = node(nt, "Math", operation="SUBTRACT")
        turn.inputs[0].default_value = 1
        nt.links.new(sheets["normal"].outputs[0], split.inputs[0])
        nt.links.new(split.outputs[0], join.inputs[0])
        nt.links.new(split.outputs[1], turn.inputs[1])
        nt.links.new(turn.outputs[0], join.inputs[1])
        nt.links.new(split.outputs[2], join.inputs[2])
        nm = node(nt, "NormalMap", uv_map="uv")
        # the net of furrows and pores (skin_micro.py), twice: as it lies, and turned a quarter and larger
        vec = lambda op, *a: (lambda q: ([nt.links.new(x, q.inputs[i]) if hasattr(x, "links") else setattr(q.inputs[i], "default_value", x) for i, x in enumerate(a)], q.outputs[0])[1])(node(nt, "VectorMath", operation=op))
        flat = node(nt, "SeparateXYZ")
        nt.links.new(place.outputs[0], flat.inputs[0])
        turned = node(nt, "CombineXYZ")
        minus = [node(nt, "Math", operation="MULTIPLY") for _ in "uv"]
        for k, q in enumerate(minus):
            nt.links.new(flat.outputs[1 - k], q.inputs[0])
            q.inputs[1].default_value = -1
            nt.links.new(q.outputs[0], turned.inputs[k])
        amount, bump, cave = sheets["micro"].outputs[0], [], []
        for at, times, much in ((place.outputs[0], 50.0, 0.75), (turned.outputs[0], 31.0, 0.55)):
            t = file(nt, os.path.join(work, "micro.png"), False)
            t.extension, t.image.alpha_mode = "REPEAT", "CHANNEL_PACKED"
            nt.links.new(vec("MULTIPLY", at, (times, times, 1)), t.inputs[0])
            cut, glue = node(nt, "SeparateColor"), node(nt, "CombineXYZ")
            nt.links.new(vec("SUBTRACT", t.outputs[0], (0.5, 0.5, 0.5)), cut.inputs[0])
            nt.links.new(cut.outputs[0], glue.inputs[len(bump)])
            nt.links.new(cut.outputs[1], glue.inputs[1 - len(bump)])
            bump.append(vec("MULTIPLY", vec("MULTIPLY", glue.outputs[0], amount), (much * job["micro"], -much * job["micro"], 0)))
            same = node(nt, "CombineXYZ")
            for k in range(3):
                nt.links.new(cut.outputs[2], same.inputs[k])
            cave.append(vec("MULTIPLY", vec("MULTIPLY", same.outputs[0], amount), (much * job["micro"],) * 3))
        cave = vec("ADD", *cave)
        nt.links.new(vec("MULTIPLY", sheets["colour"].outputs[0], vec("ADD", (1, 1, 1), vec("MULTIPLY", cave, (0.50, 0.85, 0.90)))), b.inputs["Base Color"])
        nt.links.new(vec("ADD", sheets["rough"].outputs[0], vec("MULTIPLY", cave, (-0.45,) * 3)), b.inputs["Roughness"])
        nt.links.new(vec("ADD", join.outputs[0], vec("ADD", *bump)), nm.inputs[1])
        nt.links.new(nm.outputs[0], b.inputs["Normal"])
        b.inputs["Subsurface Weight"].default_value = 1.0
        b.inputs["Subsurface Radius"].default_value = (1.0, 0.32, 0.20)
        held_t, cut = node(nt, "VertexColor", layer_name="t"), node(nt, "SeparateColor")
        nt.links.new(held_t.outputs[0], cut.inputs[0])
        nt.links.new(cut.outputs[0], b.inputs["Subsurface Scale"])
        b.inputs["Specular IOR Level"].default_value = 0.42
        b.inputs["Coat Weight"].default_value = 0.04
        b.inputs["Coat Roughness"].default_value = 0.30
    # the skin: one material for the head, one for neck, shoulders and chest, each with its own sheets (skin_preview.PARTS)
    o, nt, b = mesh("body", d["body_p"], d["body_f"], d["body_uv"])
    sub = o.modifiers.new("s", "SUBSURF")
    sub.render_levels = sub.levels = job.get("sub", 3)
    sub.boundary_smooth = "PRESERVE_CORNERS"
    layer = o.data.color_attributes.new("t", "FLOAT_COLOR", "CORNER")
    layer.data.foreach_set("color", np.c_[d["body_thick"] * 0.0020, d["body_hole"], d["body_hole"], np.ones(len(d["body_hole"]))].astype("f4").ravel())
    skin(nt, b, "skin", *job["parts"]["skin"])
    m = bpy.data.materials.new("trunk")
    m.use_nodes = True
    o.data.materials.append(m)
    skin(m.node_tree, m.node_tree.nodes["Principled BSDF"], "trunk", *job["parts"]["trunk"])
    spot = d["body_uv"].reshape(len(d["body_f"]), -1, 2)
    which = (spot[..., 0].mean(1) < 0.62).astype("i4")
    if "whole" in job["parts"]:        # a whole figure: one coarser sheet of all the skin where the fine ones don't reach
        m = bpy.data.materials.new("whole")
        m.use_nodes = True
        o.data.materials.append(m)
        skin(m.node_tree, m.node_tree.nodes["Principled BSDF"], "whole", *job["parts"]["whole"])
        inside = [((spot[..., 0] > u) & (spot[..., 0] < u + w) & (1 - spot[..., 1] > v) & (1 - spot[..., 1] < v + h)).all(1) for u, v, w, h in (job["parts"][k] for k in ("skin", "trunk"))]
        which = np.where(np.where(which == 0, *inside), which, 2)
    o.data.polygons.foreach_set("material_index", which.astype("i4"))
    # the eyes
    for k in ("1", "-1"):
        o, nt, b = mesh("eye" + k, d[f"eye{k}_p"], d[f"eye{k}_f"], d[f"eye{k}_uv"])
        sub = o.modifiers.new("s", "SUBSURF")
        sub.render_levels = sub.levels = 2
        c, r, h, i = (held(nt, k + n, d[f"eye{k}_{n}"]) for n in ("col", "rough", "dome", "iris"))
        nt.links.new(c.outputs[0], b.inputs["Base Color"])
        nt.links.new(r.outputs[0], b.inputs["Coat Roughness"])
        bump = node(nt, "Bump")
        bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 1.0, 0.01
        nt.links.new(h.outputs[0], bump.inputs["Height"])
        nt.links.new(bump.outputs[0], b.inputs["Coat Normal"])
        b.inputs["Coat Weight"].default_value, b.inputs["Coat IOR"].default_value = 1.0, 1.376
        b.inputs["Specular IOR Level"].default_value, b.inputs["Roughness"].default_value = 0.0, 0.6
        white = node(nt, "Math", operation="MULTIPLY_ADD")
        nt.links.new(i.outputs[0], white.inputs[0])
        white.inputs[1].default_value, white.inputs[2].default_value = -0.35, 0.35
        nt.links.new(white.outputs[0], b.inputs["Subsurface Weight"])
        b.inputs["Subsurface Radius"].default_value, b.inputs["Subsurface Scale"].default_value = (1.0, 0.45, 0.30), 0.0015
    # the pieces round them (eye_pieces.look)
    o, nt, b = mesh("pieces", d["pieces_p"], d["pieces_f"], d["pieces_uv"])
    look = d["pieces_look"]
    for name, a in (("c", np.c_[look[:, :3], np.ones(len(look))]), ("k", np.c_[look[:, 3], look[:, 4], look[:, 4], np.ones(len(look))])):
        layer = o.data.color_attributes.new(name, "FLOAT_COLOR", "CORNER")
        layer.data.foreach_set("color", a.astype("f4").ravel())
    c, k = node(nt, "VertexColor", layer_name="c"), node(nt, "VertexColor", layer_name="k")
    cut = node(nt, "SeparateColor")
    nt.links.new(c.outputs[0], b.inputs["Base Color"])
    nt.links.new(k.outputs[0], cut.inputs[0])
    nt.links.new(cut.outputs[0], b.inputs["Alpha"])
    nt.links.new(cut.outputs[1], b.inputs["Specular IOR Level"])
    b.inputs["Roughness"].default_value = 0.12
    # lashes and brows: the game's cards with their hairs
    for name, path in (("lash", os.path.join(work, "eye", "lash.png")), ("brow", os.path.join(work, f"brow_{sex}.png"))):
        uv = d[name + "_uv"].copy()
        if name == "lash":
            band = np.floor(uv[:, 1] * 3 - 1e-6)
            uv[:, 1] = 1 - (band + np.minimum((uv[:, 1] * 3 - band) / job["lash"], 0.995)) / 3
        o, nt, b = mesh(name, d[name + "_p"], d[name + "_f"], uv)
        o.modifiers.new("s", "SUBSURF").render_levels = 2
        t = file(nt, path, False)
        dark = node(nt, "VectorMath", operation="SCALE")
        dark.inputs[0].default_value = [x * (0.45 if name == "lash" else 1.0) for x in job["hair"]]
        nt.links.new(t.outputs[0], dark.inputs["Scale"])
        nt.links.new(dark.outputs[0], b.inputs["Base Color"])
        nt.links.new(t.outputs[1], b.inputs["Alpha"])
        b.inputs["Roughness"].default_value = 0.45
        b.inputs["Specular IOR Level"].default_value = 0.3
    if "style" in job:
        for path in (job["style"], job["under"]):
            if not os.path.exists(path):
                continue
            was = set(bpy.data.objects)
            bpy.ops.wm.alembic_import(filepath=path, as_background_job=False)
            for o in set(bpy.data.objects) - was:
                if o.type not in ("CURVES", "CURVE"):
                    continue
                q = np.empty(len(o.data.attributes["position"].data) * 3, "f4")
                o.data.attributes["position"].data.foreach_get("vector", q)
                place = np.array(o.matrix_world)
                q = (q.reshape(-1, 3) @ place[:3, :3].T + place[:3, 3]) * 0.01 + d["head"]        # centimetres from the head's bone
                o.matrix_world.identity()
                o.data.attributes["position"].data.foreach_set("vector", q.astype("f4").ravel())
                r = np.empty(len(q), "f4")
                o.data.attributes["radius"].data.foreach_get("value", r)
                o.data.attributes["radius"].data.foreach_set("value", r * 0.01)
                print("HAIR", os.path.basename(path), len(o.data.curves), q.min(0), q.max(0))
                h = bpy.data.materials.new("hair")
                h.use_nodes = True
                nt = h.node_tree
                nt.nodes.clear()
                b, end = node(nt, "BsdfHairPrincipled"), node(nt, "OutputMaterial")
                b.parametrization = "COLOR"
                b.inputs["Color"].default_value = (*job["tone"], 1)
                b.inputs["Roughness"].default_value, b.inputs["Radial Roughness"].default_value = 0.30, 0.45
                b.inputs["IOR"].default_value = job["shine"]
                if "Random Color" in b.inputs:
                    b.inputs["Random Color"].default_value = 0.35
                nt.links.new(b.outputs[0], end.inputs[0])
                o.data.materials.clear()
                o.data.materials.append(h)
    if "wear" in job:        # clothes and strands of a race's own (tools/races/folk/dress.py)
        sys.path.insert(0, os.path.dirname(job["wear"]))
        __import__(os.path.basename(job["wear"])[:-3]).put_on(job, mesh, node, held)
    for name in job["skip"]:
        if name in bpy.data.objects:
            bpy.data.objects.remove(bpy.data.objects[name])


def draw(job):
    """The pictures: one person, or several side by side (job["group"]: a job each, with "at" and "yaw" and "height")."""
    import bpy
    from mathutils import Matrix, Vector
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    for one in job.get("group", [job]):
        was = set(bpy.data.objects)
        person(one)
        for o in set(bpy.data.objects) - was:
            o.matrix_world = Matrix.Translation(one.get("at", (0, 0, 0))) @ Matrix.Rotation(np.radians(one.get("yaw", 0.0)), 4, "Z") @ Matrix.Scale(one.get("height", 1.0), 4) @ o.matrix_world
    # light: a window to one side, a weak fill, a rim
    at = Vector(job["centre"])

    def area(az, el, far, size, power, colour):
        l = bpy.data.lights.new("a", "AREA")
        l.energy, l.size, l.color = power, size, colour
        a = bpy.data.objects.new("a", l)
        az, el = np.radians(az), np.radians(el)
        a.location = at + Vector((np.sin(az) * np.cos(el), -np.cos(az) * np.cos(el), np.sin(el))) * far
        a.rotation_euler = (a.location - at).to_track_quat("Z", "Y").to_euler()
        s.collection.objects.link(a)
    if job["light"] == "none":
        pass
    elif job["light"] == "side":        # a low warm sun from one side behind, the sky from the other: shine and relief show
        area(82, 24, 1.5, 0.35, 34, (1.0, 0.86, 0.70))
        area(-35, 28, 1.6, 0.5, 16, (0.84, 0.92, 1.0))
    else:
        area(job["key"], 30, 1.5, 0.45, 26, (1.0, 0.965, 0.92))
        area(50, 8, 1.8, 1.6, 7, (0.80, 0.90, 1.0))
        area(150, 25, 1.2, 0.5, 9, (0.88, 0.94, 1.0))
    if "stage" in job:        # several people on plain ground
        sys.path.insert(0, os.path.dirname(job["stage"]))
        __import__(os.path.basename(job["stage"])[:-3]).stage(job, s)
    w = bpy.data.worlds.new("w")
    s.world, w.use_nodes = w, True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.72, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.16
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    s.collection.objects.link(cam)
    s.camera = cam
    eye, look = Vector(job["cam"]), Vector(job["look"])
    cam.location = eye
    cam.rotation_euler = (eye - look).to_track_quat("Z", "Y").to_euler()
    cam.data.sensor_width = 36
    cam.data.lens = 36 * (eye - look).length / job["wide"]
    cam.data.clip_start = 0.02
    s.render.engine = "CYCLES"
    s.cycles.samples, s.cycles.use_denoising = job["samples"], job.get("denoise", True)
    s.cycles.transparent_max_bounces = 24
    s.cycles.max_bounces = 4
    s.view_settings.view_transform = "Raw"
    s.view_settings.exposure = -1.0
    s.render.resolution_x, s.render.resolution_y = job["px"], job["py"]
    s.render.image_settings.file_format, s.render.image_settings.color_depth = "PNG", "16"
    s.render.filepath = job["out"]
    if "border" in job:        # one figure of a row, on nothing: laid over the ground afterwards
        s.render.film_transparent, s.render.image_settings.color_mode = True, "RGBA"
        s.render.use_border = True
        s.render.border_min_x, s.render.border_max_x = job["border"]
    bpy.ops.render.render(write_still=True)
    print("RENDERED")


if __name__ == "__main__":
    if "--" in sys.argv:
        draw(json.load(open(sys.argv[sys.argv.index("--") + 1])))
    else:
        main(*sys.argv[1:4], sys.argv[4:])
