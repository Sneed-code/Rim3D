"""Films of the troll and the dead on plain ground, with a person for size: the game's own body, sheets and clips, one clip run into the next as the game does it.

  python3 tools/monsters/film_undead.py <who> <folder with Body.npz, Moves.npz and T_*.png> <frames folder> <shot> [--size 960x540] [--samples 10] [--part 0/2] [--only 3,40] [--coat bog] [--marks 1,0.5,0,1] [--tint 0.9,1,0.8] [--one Troll:7]
  python3 tools/monsters/film_undead.py cut <out.mp4> <frames folder>/<shot> ... [--title "words"]

Needs $SCANS/h/sky.hdr like show_undead.py. Shots are below: what it does, from when to when of each clip."""
import glob
import math
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
FPS, MIX = 24, 0.18
# name: (clips with from and to, eye, what it looks at, lens, goes along with it)
SHOTS = {
    "Troll": {
        "row": ([("Idle", 0, 9.9)], (6.6, -4.4, 1.75), (0.25, 0.0, 1.55), 50, False),
        "stand": ([("Idle", 1.6, 4.9), ("Idle", 6.2, 8.4), ("Roar", 0, 3.0)], (6.0, -4.0, 1.7), (0.45, 0.05, 1.50), 38, False),
        "fight": ([("Idle", 0, 0.3), ("Attack", 0, 1.1), ("AttackL", 0.0, 1.1), ("AttackBite", 0, 1.7)], (5.4, 4.2, 1.6), (0.7, 0.0, 1.45), 38, False),
        "way": ([("Walk", 0, 2.75), ("Run", 0, 2.25)], (2.6, -6.4, 1.5), (0.35, 0, 1.35), 40, True),
        "death": ([("Idle", 0, 0.3), ("Death", 0, 3.4)], (4.2, -5.0, 1.8), (0.9, 0, 0.9), 36, False),
    },
    "Lich": {
        "stand": ([("Idle", 1.4, 5.0), ("Roar", 0, 2.6)], (4.3, -2.9, 1.6), (0.25, 0.0, 1.30), 42, False),
        "fight": ([("Idle", 0, 0.3), ("Attack", 0, 1.15), ("AttackL", 0, 1.35), ("Raise", 0, 2.9)], (4.5, 3.0, 1.6), (0.4, 0.0, 1.20), 38, False),
        "way": ([("Walk", 0, 2.6), ("Run", 0, 2.2)], (2.2, -5.2, 1.5), (0.1, 0, 1.05), 42, True),
        "death": ([("Idle", 0, 0.3), ("Death", 0, 3.0)], (3.4, -3.8, 1.7), (0.2, 0, 0.75), 37, False),
    },
    "Wraith": {
        "stand": ([("Idle", 1.4, 5.4), ("Roar", 0, 2.4)], (4.6, -2.9, 1.6), (0.2, 0.0, 1.22), 38, False),
        "fight": ([("Idle", 0, 0.3), ("Attack", 0, 0.95), ("AttackL", 0, 0.95), ("AttackBite", 0, 1.5)], (4.7, 3.3, 1.6), (0.5, 0.0, 1.20), 38, False),
        "way": ([("Walk", 0, 1.8), ("Run", 0, 2.0)], (2.0, -4.6, 1.5), (-0.1, 0, 1.12), 42, True),
        "death": ([("Idle", 0, 0.3), ("Death", 0, 3.0)], (3.4, -4.2, 1.7), (0.3, 0, 0.85), 36, False),
    },
    "Skeleton": {
        "stand": ([("Lurk", 0, 0.7), ("Spring", 0, 1.7), ("Idle", 1.4, 3.8), ("Roar", 0, 2.2)], (4.4, -2.9, 1.5), (0.35, 0.0, 1.02), 42, False),
        "fight": ([("Idle", 0, 0.3), ("Attack", 0, 0.90), ("AttackL", 0, 1.05), ("AttackBite", 0, 1.20)], (4.3, 3.2, 1.5), (0.6, 0.0, 1.02), 40, False),
        "way": ([("Walk", 0, 2.2), ("Run", 0, 1.9)], (2.2, -5.0, 1.4), (0.3, 0, 0.98), 42, True),
        "death": ([("Idle", 0, 0.3), ("Death", 0, 2.6)], (3.2, -3.6, 1.6), (0.1, 0, 0.62), 38, False),
    },
    "DeadGuard": {
        "stand": ([("Lurk", 0, 0.7), ("Spring", 0, 1.7), ("Idle", 1.4, 3.8), ("Roar", 0, 2.2)], (4.4, -2.9, 1.5), (0.35, 0.0, 1.02), 42, False),
        "fight": ([("Idle", 0, 0.3), ("Attack", 0, 1.0), ("AttackL", 0, 1.25), ("AttackBite", 0, 1.0)], (4.3, 3.2, 1.5), (0.6, 0.0, 1.02), 40, False),
        "way": ([("Walk", 0, 2.2), ("Run", 0, 1.9)], (2.2, -5.0, 1.4), (0.3, 0, 0.98), 42, True),
        "death": ([("Idle", 0, 0.3), ("Death", 0, 2.6)], (3.2, -3.6, 1.6), (0.1, 0, 0.62), 38, False),
    },
    "DeadKnight": {
        "stand": ([("Lurk", 0, 0.7), ("Spring", 0, 1.7), ("Idle", 1.4, 3.8), ("Roar", 0, 2.2)], (4.4, -2.9, 1.5), (0.35, 0.0, 1.02), 42, False),
        "fight": ([("Idle", 0, 0.3), ("Attack", 0, 1.4), ("AttackL", 0, 1.45), ("AttackBite", 0, 2.0)], (4.3, 3.2, 1.5), (0.6, 0.0, 1.02), 40, False),
        "way": ([("Walk", 0, 2.2), ("Run", 0, 1.9)], (2.2, -5.0, 1.4), (0.3, 0, 0.98), 42, True),
        "death": ([("Idle", 0, 0.3), ("Death", 0, 2.6)], (3.2, -3.6, 1.6), (0.1, 0, 0.62), 38, False),
    },
}


def option(name, other):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else other


def cut(out, folders):
    lines = []
    for f in folders:
        lines += [f"file '{os.path.abspath(p)}'\nduration {1 / FPS:.6f}" for p in sorted(glob.glob(f + "/[0-9]*.jpg"))]
    open(out + ".txt", "w").write("\n".join(lines) + "\n")
    title = option("--title", "")
    draw = ["-vf", f"drawtext=text='{title}':x=18:y=16:fontsize=20:fontcolor=white@0.8:fontfile=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"] if title else []
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", "0", "-i", out + ".txt", *draw, "-r", str(FPS), "-c:v", "libx264", "-crf", "19", "-pix_fmt", "yuv420p", "-movflags", "+faststart", out], check=True)
    os.remove(out + ".txt")


def poses(moves, does):
    """Every picture's pose: clips one after the other, each blended into the next, and how far it has gone."""
    paces = {str(n): float(p) for n, p in zip(moves["names"], moves["paces"])}

    def at(clip, t):
        G, J = moves[clip + "_G"], moves[clip + "_J"]
        n = len(G) - 1
        f = t * 60 % n if paces[clip] or clip == "Idle" else min(t * 60, n)
        i, k = int(f), f - int(f)
        j = min(i + 1, n)
        return G[i] * (1 - k) + G[j] * k, J[i] * (1 - k) + J[j] * k
    out, gone, start = [], 0.0, 0.0
    for q, (clip, a, b) in enumerate(does):
        for f in range(round((b - a) * FPS)):
            t = f / FPS
            G, J = at(clip, a + t)
            pace, k = paces[clip], min(1.0, t / MIX)
            if q and k < 1:
                k = k * k * (3 - 2 * k)
                G0, J0 = at(does[q - 1][0], does[q - 1][2] + t)
                G, J, pace = G0 * (1 - k) + G * k, J0 * (1 - k) + J * k, paces[does[q - 1][0]] * (1 - k) + pace * k
            u, _, v = np.linalg.svd(G)
            out.append((u @ v, J, gone))
            gone += pace / FPS
    return out


def own(thing, seed):
    """One of them, as the game would draw it from its id: size, build, colour, marks (`vary` in assets/animal_art.json)."""
    import json
    v = next(d for d in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/animal_art.json")))["defs"] if d["def"] == thing)
    big, v = v["scale"], v["vary"]
    R = np.random.default_rng(seed)
    a, b = v["tint"][R.integers(len(v["tint"]))], v["tint"][R.integers(len(v["tint"]))]
    return big * R.uniform(*v["size"]), {k: R.uniform(*q) for k, q in v.get("build", {}).items()}, (np.array(a) + b) / 2, [R.uniform(*q) for q in v.get("marks", [])]


def built(rig, G, J, build):
    """The pose with some of its bones bigger or smaller, and all that hangs on them with them."""
    grown, at = np.ones(len(rig.names)), J.copy()
    for i, n in enumerate(rig.names):
        p = rig.parent[i]
        if p >= 0:
            at[i] = at[p] + (J[i] - J[p]) * grown[p]
            grown[i] = grown[p]
        k = next((k for k in build if n.startswith(k)), None)
        if k and not (p >= 0 and rig.names[p].startswith(k)):
            grown[i] *= build[k]
    out = np.zeros_like(rig.P)
    for k in range(4):
        b = rig.I[:, k]
        out += rig.W[:, k, None] * (np.einsum("nij,nj->ni", G[b], (rig.P - rig.head[b]) * grown[b, None]) + at[b])
    return out


def scars(t, p, file, amounts, tint):
    """Its own colour, and its own mix of the four kinds of marks (marks.py) as the game draws them: paler and pinker than the skin, sunk in."""
    import bpy
    mix = t.nodes.new("ShaderNodeMix")
    mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
    mix.inputs[0].default_value, mix.inputs[7].default_value = 1.0, (*tint, 1)
    t.links.new(p.inputs["Base Color"].links[0].from_socket, mix.inputs[6])
    colour = mix.outputs[2]
    if amounts and os.path.exists(file):
        image = t.nodes.new("ShaderNodeTexImage")
        image.image = bpy.data.images.load(file)
        image.image.colorspace_settings.name, image.image.alpha_mode = "Non-Color", "CHANNEL_PACKED"
        apart = t.nodes.new("ShaderNodeSeparateColor")
        t.links.new(image.outputs[0], apart.inputs[0])
        whole = None
        for out, much in zip([*apart.outputs, image.outputs[1]], amounts):
            m = t.nodes.new("ShaderNodeMath")
            m.operation = "MULTIPLY"
            m.inputs[1].default_value = much
            t.links.new(out, m.inputs[0])
            if whole:
                top = t.nodes.new("ShaderNodeMath")
                top.operation = "MAXIMUM"
                t.links.new(whole, top.inputs[0]), t.links.new(m.outputs[0], top.inputs[1])
                m = top
            whole = m.outputs[0]
        flesh = t.nodes.new("ShaderNodeMix")                     # half its own colour, half scar
        flesh.data_type = "RGBA"
        flesh.inputs[0].default_value, flesh.inputs[7].default_value = 0.55, (0.42, 0.24, 0.20, 1)
        t.links.new(colour, flesh.inputs[6])
        over = t.nodes.new("ShaderNodeMix")
        over.data_type = "RGBA"
        t.links.new(whole, over.inputs[0]), t.links.new(colour, over.inputs[6]), t.links.new(flesh.outputs[2], over.inputs[7])
        colour = over.outputs[2]
        bump = t.nodes.new("ShaderNodeBump")
        bump.invert, bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = True, 0.9, 0.02
        t.links.new(whole, bump.inputs["Height"])
        if p.inputs["Normal"].is_linked:
            t.links.new(p.inputs["Normal"].links[0].from_socket, bump.inputs["Normal"])
        t.links.new(bump.outputs[0], p.inputs["Normal"])
    t.links.new(colour, p.inputs["Base Color"])


def main():
    import bpy
    from mathutils import Vector
    from rig import Rig
    from show_onlooker import camera, person, setup, stage
    who, folder, frames, shot = sys.argv[1:5]
    coat = option("--coat", "")
    does, eye, to, lens, along = SHOTS[who][shot]
    rig, moves = Rig(folder, who), np.load(folder + "/Moves.npz")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    me = bpy.data.meshes.new(who)
    me.from_pydata(rig.P.tolist(), [], rig.F.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.uv_layers.new(name="UV").data.foreach_set("uv", rig.d["UV"][rig.F.ravel()].astype(np.float32).ravel())
    me.polygons.foreach_set("material_index", rig.d["slot"])
    marks = [float(q) for q in option("--marks", "").split(",") if q]
    tint = [float(q) for q in option("--tint", "1,1,1").split(",")]
    size, build = 1.0, {}
    if "--one" in sys.argv:                                      # one of many: --one Troll:7
        thing, seed = option("--one", "").split(":")
        size, build, tint, marks = own(thing, int(seed))
        print(thing, seed, round(size, 2), build, tint, marks)
    for tag in ("Skin", "Hard", "Gear")[:int(rig.d["slot"].max()) + 1]:
        m = bpy.data.materials.new(tag)
        m.use_nodes = True
        t = m.node_tree
        p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")

        def tex(what):
            file = next((q for q in (f"{folder}/T_{who}_{coat}_{tag}_{what}.png", f"{folder}/T_{who}_{tag}_{what}.png") if os.path.exists(q)), None)
            if not file:
                return None
            n = t.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(file)
            if what not in ("BaseColor", "Glow"):
                n.image.colorspace_settings.name = "Non-Color"
            return n.outputs[0]
        for what, slot in (("BaseColor", "Base Color"), ("Rough", "Roughness"), ("Metal", "Metallic"), ("Glow", "Emission Color")):
            o = tex(what)
            if o:
                t.links.new(o, p.inputs[slot])
                if what == "Glow":
                    p.inputs["Emission Strength"].default_value = 9.0
        if tag == "Skin" and who in ("Troll",):
            p.inputs["Subsurface Weight"].default_value, p.inputs["Subsurface Scale"].default_value = 0.12, 0.012
        bumps = tex("Normal")
        if bumps:
            n = t.nodes.new("ShaderNodeNormalMap")
            t.links.new(bumps, n.inputs["Color"]), t.links.new(n.outputs[0], p.inputs["Normal"])
        if tag == "Skin" and p.inputs["Base Color"].is_linked:
            scars(t, p, f"{folder}/T_{who}_Marks.png", marks, tint)
        me.materials.append(m)
    o = bpy.data.objects.new(who, me)
    bpy.context.scene.collection.objects.link(o)
    stage(float(option("--light", "1.0")))
    if not along:
        person(-0.6, 1.9 if eye[1] < 0 else -1.9)
    setup(option("--size", "960x540"), int(option("--samples", "10")), 0.1)
    lamps = {q: q.location.copy() for q in bpy.data.objects if q.type == "LIGHT"}
    s = bpy.context.scene
    s.render.use_simplify, s.cycles.texture_limit_render = True, "2048"
    s.cycles.max_bounces = 3
    all_ = poses(moves, does)
    a, b = map(int, option("--part", "0/1").split("/"))
    only = [int(q) for q in option("--only", "").split(",") if q]
    os.makedirs(f"{frames}/{shot}", exist_ok=True)
    print(shot, len(all_), "pictures", flush=True)
    for f in only or range(a, len(all_), b):
        file = f"{frames}/{shot}/{f:04d}.jpg"
        if os.path.exists(file) and not only:
            continue
        G, J, gone = all_[f]
        go = np.array((gone, 0, 0)) if along else 0
        me.vertices.foreach_set("co", (built(rig, G, J, build) * size + go).astype(np.float32).ravel())
        me.update()
        for q in lamps:
            q.location = lamps[q] + Vector((gone if along else 0, 0, 0))
        camera(np.array(eye) + go, np.array(to) + go, lens)
        s.render.filepath = file
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    if sys.argv[1] == "cut":
        cut(sys.argv[2], [q for i, q in enumerate(sys.argv[3:], 3) if not q.startswith("--") and sys.argv[i - 1] != "--title"])
    else:
        main()
