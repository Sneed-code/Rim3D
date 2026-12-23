# Pictures of dressed people of any build, in the cloud (docs/design/body-builds.md): the sliders go through the game's own
# BodyBuild.h (compiled here), the shapes, joints, cover mask and poses are those of build_check.py's fit.
#   python tools/makehuman/build_check.py fit CreatorMale <work>      (and CreatorFemale; the pictures' folders must stay)
#   blender -b --python tools/makehuman/build_show.py -- <work> <people.json> <out.jpg>
# people.json: {"size": [w, h], "samples": 32, "camera": [from, to, lens], "ambient": 0.45, "lamps": [[place, power, size, colour]], "people": [{"sex": "m", "at": [x, y], "turn": 0,
#   "sliders": {"weight": 2, ...}, "wear": ["Tank", "JeansClassic"], "pose": "stand", "skin": <file>, "tint": [r, g, b], "scale": 1, "old": true for the old body}]}
import ctypes
import json
import math
import os
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
SLIDERS = ("weight", "fatBelly", "fatHips", "fatUpper", "muscle", "muscleTorso", "muscleArms", "muscleLegs", "definition", "frame")
TEXTURE = 2048      # pictures are brought down to this: a line-up has some forty
API = """
#include "ColonySim/BodyBuild.h"
extern "C" int build(int female, const float* v, float* morphs, const char** names, float* pose) {
    colony::BodySliders s; s.female = female != 0;
    s.weight = v[0]; s.fatBelly = v[1]; s.fatHips = v[2]; s.fatUpper = v[3]; s.muscle = v[4]; s.muscleTorso = v[5];
    s.muscleArms = v[6]; s.muscleLegs = v[7]; s.definition = v[8]; s.frame = v[9];
    int n = 0;
    for (const auto& m : colony::bodyMorphs(s)) { morphs[n] = m.weight; names[n++] = m.name; }
    const colony::BodyPose p = colony::bodyPose(s);
    const float out[] = {p.arm, p.leg, p.hand, p.foot, p.armClear, p.legClear, colony::clothBend(s), colony::muscleDefinition(s)};
    for (int i = 0; i < 8; ++i) pose[i] = out[i];
    return n;
}
"""

COATS = ("HoodedJacket", "UniformJacket", "CardiganLong", "WinterCoat", "VikingTunic", "TunicMycenaean", "TacticalVest")


def rules():
    folder = tempfile.mkdtemp()
    src, lib = os.path.join(folder, "b.cpp"), os.path.join(folder, "b.so")
    open(src, "w").write(API)
    subprocess.check_call(["g++", "-std=c++20", "-O1", "-shared", "-fPIC", "-I" + os.path.join(HERE, "..", "..", "game", "Plugins", "ColonySim",
                                                                                               "Source", "ColonySim", "Public"), src, "-o", lib])
    return ctypes.CDLL(lib)


def build_of(lib, female, sliders):
    v = (ctypes.c_float * 10)(*[float(sliders.get(k, 0)) for k in SLIDERS])
    m, names, p = (ctypes.c_float * 20)(), (ctypes.c_char_p * 20)(), (ctypes.c_float * 8)()
    n = lib.build(int(female), v, m, names, p)
    return {names[i].decode(): m[i] for i in range(n)}, list(p)


def turn_y(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def bones_of(fit, pose, build):
    """Each bone's matrix in this pose, with the build's joints, clear arms and legs, hands and feet (FMakeHumanSuitNode)."""
    arm, leg, hand, foot, arm_clear, leg_clear = build[:6]
    m, heads = fit.d["pose/" + pose].copy(), fit.d["heads"]
    bones, parents = fit.meta["bones"], fit.meta["parents"]

    def under(top):
        out = []
        for j, b in enumerate(bones):
            q = b
            while q and q != top:
                q = parents[q]
            if q:
                out.append(j)
        return out

    def at(b):
        i = bones.index(b)
        return (m[i] @ np.r_[heads[i], 1])[:3]
    for first, end, move, clear in (("upperarm_", "hand_", arm, arm_clear), ("thigh_", "foot_", leg, leg_clear)):
        for side in "lr":
            top, chain = first + side, under(first + side)
            sign = 1.0 if heads[bones.index(top)][0] > 0 else -1.0
            carry = m[bones.index(parents[top])][:3, :3] @ np.array([sign * move, 0.0, 0.0])
            for j in chain:
                m[j][:3, 3] += carry
            a, b = at(top), at(end + side)
            now = math.degrees(math.atan2(sign * (b - a)[0], -(b - a)[2]))
            if 0 < clear and now < clear and abs(now) < 60:
                r = turn_y(-sign * (clear - now))
                for j in chain:
                    m[j][:3, :3] = r @ m[j][:3, :3]
                    m[j][:3, 3] = r @ (m[j][:3, 3] - a) + a
    for first, size in (("hand_", hand), ("foot_", foot)):
        for side in "lr":
            a = at(first + side)
            for j in under(first + side):
                m[j][:3, :3] = m[j][:3, :3] * size
                m[j][:3, 3] = (m[j][:3, 3] - a) * size + a
    if leg_clear:      # the feet stay flat
        for side in "lr":
            a, sign = at("foot_" + side), 1.0 if heads[bones.index("foot_" + side)][0] > 0 else -1.0
            r = turn_y(sign * leg_clear * 0.6)
            for j in under("foot_" + side):
                m[j][:3, :3], m[j][:3, 3] = r @ m[j][:3, :3], r @ (m[j][:3, 3] - a) + a
    return m


def posed(fit, tag, morphs, pose, m, bend):
    p = fit.d[tag + "/base"].astype(np.float64)
    weights = dict(morphs)
    if tag != "body":
        weights.update({k: v * bend for k, v in fit.meta["poses"][pose].items()})
    for name, w in weights.items():
        k = fit.d.get(tag + "/key/" + name)
        if k is not None and w and not tag.endswith("Eyes"):       # (the fit takes them for a garment; the game doesn't)
            p = p + k * w
    ids, w = fit.d[tag + "/bones"], fit.d[tag + "/weights"]
    h = np.concatenate([p, np.ones((len(p), 1))], axis=1)
    return sum(np.einsum("nij,nj->ni", m[ids[:, i]][:, :3, :], h) * w[:, i, None] for i in range(4))


def picture(path, data=False):
    import bpy
    im = bpy.data.images.load(path, check_existing=True)
    if max(im.size) > TEXTURE:
        im.scale(im.size[0] * TEXTURE // max(im.size), im.size[1] * TEXTURE // max(im.size))
    if data:
        im.colorspace_settings.name = "Non-Color"
    return im


def material(name, colour, alpha, rough, normal=None, tint=None, muscle=None, lines=0.0, skin=False):
    import bpy
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n, link = m.node_tree.nodes, m.node_tree.links.new
    b = n["Principled BSDF"]
    b.inputs["Roughness"].default_value = rough
    if colour:
        t = n.new("ShaderNodeTexImage")
        t.image = picture(colour)
        out = t.outputs[0]
        if tint:
            mix = n.new("ShaderNodeMix")
            mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
            mix.inputs[0].default_value = 1.0
            mix.inputs[7].default_value = (*tint, 1)
            link(out, mix.inputs[6])
            out = mix.outputs[2]
        link(out, b.inputs["Base Color"])
        if alpha:
            link(t.outputs[1], b.inputs["Alpha"])
    if skin:
        b.inputs["Subsurface Weight"].default_value = 0.12
        b.inputs["Subsurface Radius"].default_value = (0.012, 0.004, 0.002)
    last = None
    for file, strength in ((normal, 0.8), (muscle, 1.8 * lines)):       # (the two are averaged below)
        if file and strength and os.path.exists(file):
            t, k = n.new("ShaderNodeTexImage"), n.new("ShaderNodeNormalMap")
            t.image = picture(file, True)
            k.inputs[0].default_value = strength
            flip = n.new("ShaderNodeSeparateColor"), n.new("ShaderNodeCombineColor"), n.new("ShaderNodeMath")
            flip[2].operation = "SUBTRACT"         # Unreal's green is the other way round
            flip[2].inputs[0].default_value = 1.0
            link(t.outputs[0], flip[0].inputs[0])
            link(flip[0].outputs[0], flip[1].inputs[0])
            link(flip[0].outputs[1], flip[2].inputs[1])
            link(flip[2].outputs[0], flip[1].inputs[1])
            link(flip[0].outputs[2], flip[1].inputs[2])
            link(flip[1].outputs[0], k.inputs[1])
            if last is None:
                last = k.outputs[0]
            else:
                add, norm = n.new("ShaderNodeVectorMath"), n.new("ShaderNodeVectorMath")
                norm.operation = "NORMALIZE"
                link(last, add.inputs[0])
                link(k.outputs[0], add.inputs[1])
                link(add.outputs[0], norm.inputs[0])
                last = norm.outputs[0]
    if last is not None:
        link(last, b.inputs["Normal"])
    return m


def person(fit, bits, lib, who, scene):
    import bpy
    from build_check import crotch_hidden
    female = who["sex"] == "f"
    base = "CreatorFemale" if female else "CreatorMale"
    sliders = who.get("sliders", {})
    if who.get("old"):          # the tick box off (withoutBuilds in BodyBuild.h)
        sliders = {k: min(1.0, max(-1.0, sliders.get(k, 0))) for k in ("weight", "muscle")}
    morphs, build = build_of(lib, female, sliders)
    pose = who.get("pose", "stand")
    m = bones_of(fit, pose, build)
    s = who.get("scale", 1.0)
    c, q = math.cos(math.radians(who.get("turn", 0))), math.sin(math.radians(who.get("turn", 0)))
    spin = np.array([[c, -q, 0], [q, c, 0], [0, 0, 1]])
    wear = [w for w in who.get("wear", [])]
    body = posed(fit, "body", morphs, pose, m, build[6])
    low = body[:, 2].min()
    hide = np.zeros(len(fit.d["body/tris"]), bool)
    for w in wear:
        hide |= crotch_hidden(w, bits).astype(bool)
        if w in fit.meta["cover"]:
            hide |= ((bits >> fit.meta["cover"][w]) & 1).astype(bool)
    # Layers as the game draws them (docs/design/clothes-draw.md): shirts tucked into the trousers, coats puffed out over them.
    from mh_build_poses import legwear
    legs = [w for w in wear if w in fit.meta["cover"] and legwear(fit, w)]
    waist = max([fit.d["g/" + w + "/base"][:, 2].max() for w in legs], default=-9.0)
    for tag in ["body"] + ["g/" + w for w in wear]:
        p = body if tag == "body" else posed(fit, tag, morphs, pose, m, build[6])
        drawn = np.ones(len(fit.d[tag + "/tris"]), bool)
        if tag[2:] in fit.meta["cover"] and tag[2:] not in legs and legs:
            high = fit.d[tag + "/base"][:, 2]
            coat = tag[2:].startswith(COATS)
            if not coat:
                drawn = high[fit.d[tag + "/tris"]].mean(axis=1) > waist - 0.03
            if coat or high.min() < waist:
                t = fit.d[tag + "/tris"]
                n = np.zeros_like(p)
                for i in range(3):
                    np.add.at(n, t[:, i], np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]))
                n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
                p = p + n * ((0.006 if coat else 0.0) + 0.015 * np.clip((1.16 - high) / 0.12, 0, 1))[:, None]
        p = (p - [0, 0, low]) * s @ spin.T + [*who["at"], 0.012 if wear and tag else 0.0]
        tri, uv = fit.d[tag + "/tris"], fit.d[tag + "/tri_uv"]
        tri, uv = (tri[~hide], uv[~hide]) if tag == "body" else (tri[drawn], uv[drawn])
        me = bpy.data.meshes.new(tag)
        me.from_pydata(p.tolist(), [], tri.tolist())
        me.uv_layers.new().data.foreach_set("uv", uv.astype(np.float32).ravel())
        me.polygons.foreach_set("use_smooth", np.ones(len(tri), dtype=bool))
        images = [i for f in fit.meta["paint"][tag] for i in f["images"]]
        if tag == "body":
            me.materials.append(material("skin", who.get("skin") or images[0], False, 0.48, who.get("skin_normal"), who.get("tint"),
                                         who.get("muscle_map", "").replace("{base}", base), build[7], True))
        else:
            own = who.get("tints", {}).get(tag[2:])
            normal = next((i for i in images if "norm" in os.path.basename(i).lower()), None)
            me.materials.append(material(tag, images[0] if images else None, True, 0.12 if "Eyes" in tag else 0.75, None if normal is None else None, own))
        o = bpy.data.objects.new(tag, me)
        scene.collection.objects.link(o)
        if len(tri) < 16000 and "Hair" not in tag:
            sub = o.modifiers.new("s", "SUBSURF")
            sub.levels = sub.render_levels = 1
            sub.boundary_smooth = "PRESERVE_CORNERS"


def main():
    import bpy
    from mathutils import Vector
    from build_check import cover_bits, load
    work, people, out = sys.argv[sys.argv.index("--") + 1:][:3]
    spec = json.load(open(people, encoding="utf-8"))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    lib, scene, fits = rules(), bpy.context.scene, {}
    for who in spec["people"]:
        base = "CreatorFemale" if who["sex"] == "f" else "CreatorMale"
        if base not in fits:
            f = load(os.path.join(work, base + ".npz"))
            fits[base] = f, cover_bits(os.path.join(work, base + "_garments", "cover.png"), f.d["body/tri_uv"])
        person(*fits[base], lib, {**spec.get("all", {}), **who}, scene)
    fits.clear()
    for file, size, where, turn, rough in ((spec.get("floor"), 30, (0, 0, 0), (0, 0, 0), 0.8), (spec.get("wall"), 30, (0, spec.get("wall_y", 1.6), 0), (math.pi / 2, 0, 0), 0.9)):
        if file:
            bpy.ops.mesh.primitive_plane_add(size=size, location=where, rotation=turn)
            o = bpy.context.object
            uv = o.data.uv_layers.active.data
            for d in uv:
                d.uv = d.uv * (size / 2.0)
            o.data.materials.append(material("ground", file, False, rough))
    lamps = (((-3.5, -5, 4.6), 620, 2.2, (1, 0.94, 0.86)), ((5, -3.5, 3.2), 220, 2.0, (0.8, 0.9, 1)), ((0, 1.2, 4.4), 260, 2.5, (1, 0.96, 0.9)))
    for loc, power, size, colour in spec.get("lamps", lamps):
        light = bpy.data.lights.new("l", "AREA")
        light.energy, light.size, light.color = power * spec.get("light", 1.0), size, colour
        o = bpy.data.objects.new("l", light)
        o.location = loc
        o.rotation_euler = (Vector((0, 0, 0.9)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(o)
    scene.world = bpy.data.worlds.new("w")
    scene.world.use_nodes = True
    back = scene.world.node_tree.nodes["Background"]
    back.inputs[0].default_value, back.inputs[1].default_value = (0.6, 0.68, 0.78, 1), spec.get("ambient", 0.45)
    at, to, lens = spec["camera"]
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    scene.collection.objects.link(cam)
    cam.location, cam.data.lens, scene.camera = at, lens, cam
    cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    r = scene.render
    r.engine, scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.max_bounces = "CYCLES", spec.get("samples", 24), True, 4
    r.resolution_x, r.resolution_y = spec["size"]
    r.image_settings.file_format, r.image_settings.quality, r.filepath = "JPEG", 92, out
    scene.view_settings.view_transform = "AgX"
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
