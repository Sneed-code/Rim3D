"""Films the cloth rule before beside after (docs/design/cloth.md): someone walking, someone hit and shot, awnings in wind and a blast. All that
moves is worked out by the game's own code (`cloth --people`, `--damage`, `--scene`); Blender only draws.

    blender -b -P tools/cloth/show_film.py -- <walk|hit|awning> <out folder> [first last step] [awning.glb film.bin]"""
import json
import os
import subprocess
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "../mocap/pair")]
import model  # noqa: E402
import people  # noqa: E402
import people_film  # noqa: E402
import torn_film  # noqa: E402
from cast import P  # noqa: E402
from pose import Clip, I, Retarget  # noqa: E402

FPS = 30


def look(sc, at, to, lens):
    cam = sc.camera
    if cam is None:
        cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
        sc.collection.objects.link(cam)
        sc.camera = cam
    cam.location, cam.data.lens = at, lens
    cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()


def painted(body, i, marks, wear, size=2048, name="d"):
    part = body["parts"][i]
    file = next(part["dir"] + q for q in (part["name"] + "_diffuse.png", part["name"] + ".png") if os.path.exists(part["dir"] + q))
    image = bpy.data.images.load(file, check_existing=True)
    n = image.size[0]
    a = np.empty(n * n * 4, "f4")
    image.pixels.foreach_get(a)
    a = (a.reshape(n, n, 4) * 255 + 0.5).astype("u1")
    a = np.repeat(np.repeat(a, max(1, size // n), 0), max(1, size // n), 1)
    if marks or wear:
        a[:, :, :3] = people.damage(body, i, a[:, :, :3].copy(), marks, wear=wear, name=name)
    made = bpy.data.images.new(name, len(a), len(a), alpha=True)
    made.pixels.foreach_set((a.astype("f4") / 255).ravel())
    made.pack()
    return made


def film_people(which, folder, first, last, step):
    if which == "walk":
        body = P(0.94, 0.0, 0.4, 0.5, ["female_casualsuit01"], None, "bob01", "young_darkskinned_female_diffuse.png")
        clip, start, count = "PairHoldHandsWalk", 30, 105
    else:
        body = P(1.0, 1.0, 0.5, 0.6, ["male_casualsuit04"], "shoes02", "short02", "young_lightskinned_male_diffuse.png")
        clip, start, count = "DrunkStagger", 30, 125
    way = Retarget(body, Clip(clip))
    frames = [way.at(f) for f in range(start, start + count)]
    part = people.garments(body)[0]
    hips = body["head"][I["pelvis"]][2]
    scene, pictures = {}, None
    # (Off to the side of its path so that both fit; the cloth is worked out where it really walks.)
    if which == "hit":
        def at(f, x, y, z):  # a point of the unworn body, where it is in that frame
            d, p = frames[f]
            b = I["spine_02"]
            return d[b] @ (np.array([x, y, z + hips]) - body["head"][b]) + p[b]

        ahead = frames[20][0][I["spine_02"]] @ np.array([0.0, -1.0, 0.0])
        side = frames[20][0][I["spine_02"]] @ np.array([1.0, 0.0, 0.0])
        blow = -ahead * 2.6 - side * 1.6
        scene["knocks"] = [dict(frame=18, at=at(18, 0.10, -0.14, 0.18).tolist(), speed=blow.tolist(), radius=0.24)]
        shots = [(50, 0.05, -0.14, 0.42), (57, -0.07, -0.14, 0.30)]
        scene["knocks"] += [dict(frame=f, at=at(f, x, y, z).tolist(), speed=(-ahead * 5.0).tolist(), radius=0.14) for f, x, y, z in shots]
        foot = frames[88][1][I["pelvis"]] + ahead * 1.6 + side * 0.9
        scene["gusts"] = [dict(frame=88, lasts=0.45, at=[foot[0], foot[1], 0.1], along=[0, 0, 0], out=26.0, radius=6.0)]
        marks = [[0, 0, 9, 11, 0.05, -0.14, hips + 0.42], [0, 0, 9, 77, -0.07, -0.14, hips + 0.30], [2, 0, 34, 9, 0.12, -0.12, hips + 0.14]]
        pictures = [(0, painted(body, part, [], 0.0, name="d0")), (50, painted(body, part, marks[:1], 0.0, name="d1")), (57, painted(body, part, marks[:2], 0.0, name="d2")),
                    (91, painted(body, part, marks, 0.0, name="d3"))]
    sc = torn_film.stage(1280, 720, int(os.environ.get("SAMPLES", 14)))
    if pictures:  # (the empty scene forgot them)
        pictures = [(0, painted(body, part, [], 0.0, name="d0")), (50, painted(body, part, marks[:1], 0.0, name="d1")), (57, painted(body, part, marks[:2], 0.0, name="d2")),
                    (91, painted(body, part, marks, 0.0, name="d3"))]
    old = people_film.Dressed(body, 1)
    new = people_film.Dressed(body, 2)
    moves = people.move([(body, frames)], name=which + str(first), **scene)[0]
    aside = 0.55 if which == "hit" else 0.72
    for fig, x in ((old, -aside), (new, aside)):
        for ob in fig.o:
            ob.location[0] = x
    new_cloth = new.o[part]
    node = next(n for n in new_cloth.data.materials[0].node_tree.nodes if n.type == "TEX_IMAGE" and n.image.colorspace_settings.name == "sRGB")
    path = np.array([x[I["pelvis"]] for _, x in frames])
    smooth = np.array([path[max(0, f - 12):f + 13].mean(0) for f in range(count)])
    for f in range(first, min(last, count - 1) + 1, step):
        turn, at = frames[f]
        old.set(turn, at)
        new.set(turn, at, moves, f)
        for begin, image in pictures or []:
            if f >= begin:
                node.image = image
        m = smooth[f]
        if which == "walk":
            look(sc, (m[0] + 0.5, m[1] - 3.7, 1.25), (m[0], m[1], 0.86), 52)
        else:
            look(sc, (m[0] + 0.05, m[1] - 3.3, 1.35), (m[0], m[1], 1.05), 50)
        if os.environ.get("CLOSE"):  # a look from near at the new one
            look(sc, (m[0] + aside + 0.1, m[1] - 1.7, 1.42), (m[0] + aside, m[1], 1.17), 50)
        sc.render.filepath = f"{folder}/{which}_{f:04d}.jpg"
        bpy.ops.render.render(write_still=True)


def scanned(name, scan, tile, tint=(1, 1, 1), rough=None):
    m, t, b = torn_film.nodes(name)
    where = torn_film.add(t, "ShaderNodeTexCoord")
    size = torn_film.add(t, "ShaderNodeMapping")
    size.inputs["Scale"].default_value = (1 / tile,) * 3
    t.links.new(where.outputs["Object"], size.inputs[0])
    for kind, slot in (("diff", "Base Color"), ("rough", "Roughness"), ("nor_gl", "Normal")):
        n = torn_film.add(t, "ShaderNodeTexImage", image=bpy.data.images.load(f"{torn_film.GROUND}/{scan}_{kind}_1k.jpg", check_existing=True), projection="BOX", projection_blend=0.2)
        t.links.new(size.outputs[0], n.inputs[0])
        out = n.outputs[0]
        if kind != "diff":
            n.image.colorspace_settings.name = "Non-Color"
        if kind == "diff":
            mix = torn_film.add(t, "ShaderNodeMix", data_type="RGBA", blend_type="MULTIPLY")
            mix.inputs[0].default_value = 1.0
            mix.inputs[7].default_value = (*tint, 1)
            t.links.new(out, mix.inputs[6])
            out = mix.outputs[2]
        if kind == "nor_gl":
            turned = torn_film.add(t, "ShaderNodeNormalMap")
            t.links.new(out, turned.inputs[1])
            out = turned.outputs[0]
        t.links.new(out, b.inputs[slot])
    return m


def film_awning(folder, first, last, step, glb, film):
    count = 126
    # A row of them on a wall, left as they were made, right as they hang now.
    places = [-2.72, -1.70, -0.68, 0.68 + 0.0, 1.70, 2.72]
    raw = f"{folder}/awning.raw"
    parts = model.read_glb(glb)
    model.write(raw, parts)
    scene = dict(fps=FPS, frames=count, before=90, live=3, windYaw=-0.5, wind=[[0, 0.5, 0], [1.2, 0.8, 0], [2.4, 1.3, 0], [10, 1.3, 0]], bodies=[], worn=[],
                 gusts=[dict(at_time=2.75, lasts=0.5, at=[2.0, -2.6, 0.3], out=30.0, radius=7.0)],
                 models=[dict(file=raw, mesh="PR_Awn_Tarp", at=[dict(pivot=[x, 0, 0], near=True) for x in places[3:]])])
    json.dump(scene, open(f"{folder}/awning.json", "w"))
    out = f"{folder}/awning{first}.bin"
    subprocess.check_call([people.TOOL, "--scene", f"{folder}/awning.json", film, out])
    dressed = model.read(out + ".0")
    many = sum(int((p[:, 10] > 1023.5).sum()) for _, p, _ in dressed)
    moved = np.fromfile(out, "f4").reshape(count, 3, many, 3)
    sc = torn_film.stage(1280, 720, int(os.environ.get("SAMPLES", 14)))
    wall = scanned("wall", "plastered_wall_02", 2.4)
    bpy.ops.mesh.primitive_plane_add(size=1, location=(0, 0.02, 2.0), rotation=(1.5708, 0, 0))
    bpy.context.object.scale = (14, 4.4, 1)
    bpy.context.object.data.materials.append(wall)
    looks = dict(TN_Tarp=scanned("tarp", "fabric_pattern_07", 0.9, (0.75, 0.42, 0.30)), TN_Wood=scanned("wood", "weathered_planks", 1.0), TN_Rust=scanned("rust", "rusty_metal_02", 0.6),
                 TN_Rope=scanned("rope", "fabric_pattern_07", 0.2, (0.5, 0.4, 0.25)))
    going = []
    for n, x in enumerate(places):
        base = 0
        for slot, p, tris in (parts if n < 3 else dressed):
            place = p[:, :3] + np.array([x, 0, 0])
            keys, back = np.unique(place.round(4), axis=0, return_inverse=True)  # one point where the picture's seams split it, so folds shade smooth
            back = back.ravel()
            hold = np.zeros(len(keys), int)
            hold[back] = np.arange(len(p))
            ob = torn_film.mesh(slot, place[hold], back[np.asarray(tris)].reshape(-1, 3))
            ob.data.materials.append(looks[slot])
            on = np.nonzero(p[:, 10] > 1023.5)[0] if n >= 3 else []
            if len(on):
                index = np.full(len(p), -1)
                index[on] = np.arange(base, base + len(on))
                going.append((ob, n - 3, index[hold], place[hold]))
                base += len(on)
    look(sc, (0.0, -6.6, 2.75), (0.0, -0.4, 2.25), 57)
    for f in range(first, min(last, count - 1) + 1, step):
        for ob, k, index, rest in going:
            v = rest.copy()
            v[index >= 0] = moved[f, k][index[index >= 0]]
            ob.data.vertices.foreach_set("co", v.astype("f4").ravel())
            ob.data.update()
        sc.render.filepath = f"{folder}/awning_{f:04d}.jpg"
        bpy.ops.render.render(write_still=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    which, folder = args[:2]
    os.makedirs(folder, exist_ok=True)
    first, last, step = (int(x) for x in args[2:5]) if len(args) > 4 else (0, 9999, 1)
    if which == "awning":
        film_awning(folder, first, last, step, *args[5:7])
    else:
        film_people(which, folder, first, last, step)


if __name__ == "__main__":
    main()
