"""A picture of a district built from the NC_ kit's own files, without Unreal (docs/design/city-layers.md): the placed pieces of `district --out`, the
kit's GLBs and the shared material sheets, lamps and neon burning or not. Pieces of other kits are left out, their ground is plain.

    python3 nc_view.py --place place.json --kit FOLDER --eye x,y,z --at x,y,z --out picture.png [--day] [--size 1280x720] [--samples 48] [--reach 260]
FOLDER holds pieces/*.glb and textures/T_KD_*.jpg.
"""
import argparse
import json
import math
import os
import random

import bpy
from mathutils import Vector

import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nc_set import slot_of  # noqa: E402
from nc_materials import BOTTLES, FLUIDS  # noqa: E402

NEON = {"Red": (1, .03, .02), "Pink": (1, .06, .42), "Amber": (1, .34, .03), "Cyan": (.05, .85, 1), "Blue": (.05, .16, 1), "Green": (.08, 1, .3), "Violet": (.42, .08, 1), "White": (1, .93, .85),
        "Warm": (1, .62, .3), "Cool": (.62, .82, 1), "Teal": (.06, .9, .75)}

ask = argparse.ArgumentParser()
for name in ("place", "kit", "eye", "at", "out"):
    ask.add_argument("--" + name, required=True)
ask.add_argument("--day", action="store_true")
ask.add_argument("--size", default="1280x720")
ask.add_argument("--samples", type=int, default=48)
ask.add_argument("--reach", type=float, default=260.0)
ask.add_argument("--fov", type=float, default=68.0)
ask.add_argument("--threads", type=int, default=2)
ask.add_argument("--also", default="/home/user/older", help="a folder with more pieces of the city as NAME.glb")
ask.add_argument("--older", action="store_true", help="the older city's own pieces as well, in rough colours")
ask.add_argument("--screens", help="folder of pictures for the screens")
a = ask.parse_args()
place = json.load(open(a.place))
eye, at = (Vector([float(v) for v in s.split(",")]) for s in (a.eye, a.at))
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
random.seed(4)


def sheet(m, name, into, colour=True, scale=None):
    n = m.node_tree.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(os.path.join(a.kit, "textures", name), check_existing=True)
    if not colour:
        n.image.colorspace_settings.name = "Non-Color"
    if into is not None:
        m.node_tree.links.new(n.outputs[0], into)
    return n


REAL = []


def real_material(slot):
    """The game's own surfaces as materials.py has them, from the scans in RIM3D_SCANS; None where that is not there."""
    if not os.environ.get("RIM3D_SCANS"):
        return None
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import materials
    if not REAL:
        try:
            materials.build_ours(0.0 if a.day else 1.0)
        except (FileNotFoundError, KeyError) as e:
            print("real surfaces end at", e)
        REAL.extend(m.name for m in bpy.data.materials)
        for m in bpy.data.materials:
            for q in m.node_tree.nodes if m.node_tree else ():
                if q.type == "ATTRIBUTE" and q.attribute_type == "INSTANCER":
                    q.attribute_type = "OBJECT"
    return bpy.data.materials[slot] if slot in REAL else None


OLD = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../data/city/district_materials.json")))


def old_material(m, slot, b, night):
    """The older city's slots, roughly: its tint and shine, no scans. Only for what stands behind the new kit."""
    row = OLD.get(slot)
    if not row:
        return False
    if row["kind"] == "glow" or row["kind"] == "lamp_glass":
        c = row.get("colour") or row.get("core")
        b.inputs["Emission Color"].default_value = (*c, 1); b.inputs["Emission Strength"].default_value = 6.0 * night
        return True
    base = {"leaf": (.05, .11, .02), "plaster": (.42, .4, .36), "ground": (.1, .1, .1), "clear_glass": (.02, .03, .03)}.get(row["kind"], (.3, .29, .27))
    tint = row.get("colour") or (random.choice(row["palette"]) if row.get("palette") else row.get("tint")) or (1, 1, 1)
    col = tint if row["kind"] == "simple" or row.get("palette") else [x * y for x, y in zip(base, tint)]
    nodes, links = m.node_tree.nodes, m.node_tree.links
    n, r, geo = nodes.new("ShaderNodeTexNoise"), nodes.new("ShaderNodeValToRGB"), nodes.new("ShaderNodeNewGeometry")
    n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = 3.0, 8.0
    links.new(geo.outputs["Position"], n.inputs["Vector"]); links.new(n.outputs[0], r.inputs[0])
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (*[.7 * v for v in col], 1), (*[min(1, 1.15 * v) for v in col], 1)
    links.new(r.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value = row.get("rough", .7) or .7, row.get("metal", 0) or 0
    if row["kind"] == "ground" and night:  # damp, with puddles, as the game's streets are
        wet = nodes.new("ShaderNodeMapRange")
        pools = nodes.new("ShaderNodeTexNoise"); pools.inputs["Scale"].default_value = .4
        links.new(geo.outputs["Position"], pools.inputs["Vector"]); links.new(pools.outputs[0], wet.inputs[0])
        for k, v in enumerate((.44, .54, .32, .04)):
            wet.inputs[k + 1].default_value = v
        links.new(wet.outputs[0], b.inputs["Roughness"])
    return True


def material(slot):
    slot = slot.split(".")[0]
    m = bpy.data.materials.get("@" + slot)
    if m:
        return m
    if not slot.startswith(("KD_", "NC_")) and slot not in ("FINISH", "LITWIN", "OFFICE"):
        m = real_material(slot)
        if m:
            return m
    m = bpy.data.materials.new("@" + slot)
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    b = nodes["Principled BSDF"]
    night = 0.0 if a.day else 1.0
    if slot in ("LITPANE", "PANE", "SR_Glass", "TOWERGLASS"):
        return material("LITWIN")
    if slot in BOTTLES or slot in FLUIDS:   # coloured glass and what is in it, as the game has them
        import materials
        materials.simple(slot, FLUIDS[slot], .05) if slot in FLUIDS else materials.clear_glass(slot, BOTTLES[slot][0], .05, BOTTLES[slot][1])
        bpy.data.materials.remove(m)
        m = bpy.data.materials[slot]
        m.name = "@" + slot
        return m
    if slot.startswith("KD_") or slot == "FINISH":
        kd = "ConcreteSmooth" if slot == "FINISH" else slot[3:]
        if not os.path.exists(os.path.join(a.kit, "textures", "T_KD_%s_BaseColor.jpg" % kd)):
            kd = "PaintedSteel"
        calm = "C" if os.path.exists(os.path.join(a.kit, "textures", "T_KDC_%s_BaseColor.jpg" % kd)) else ""
        col = sheet(m, "T_KD%s_%s_BaseColor.jpg" % (calm, kd), None)
        mul = nodes.new("ShaderNodeMix")
        mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
        mul.inputs[0].default_value = 1.0
        links.new(col.outputs[0], mul.inputs[6])
        if slot == "FINISH":
            mul.inputs[7].default_value = (.62, .6, .57, 1)
        else:
            v = nodes.new("ShaderNodeVertexColor")
            v.layer_name = "Col"
            links.new(v.outputs[0], mul.inputs[7])
        links.new(mul.outputs[2], b.inputs["Base Color"])
        orm = sheet(m, "T_KD%s_%s_ORM.jpg" % (calm, kd), None, False)
        sep = nodes.new("ShaderNodeSeparateColor")
        links.new(orm.outputs[0], sep.inputs[0])
        links.new(sep.outputs[1], b.inputs["Roughness"])
        links.new(sep.outputs[2], b.inputs["Metallic"])
        nor = sheet(m, "T_KD_%s_Normal.jpg" % kd, None, False)
        nm = nodes.new("ShaderNodeNormalMap")
        links.new(nor.outputs[0], nm.inputs["Color"])
        links.new(nm.outputs[0], b.inputs["Normal"])
    elif slot == "OFFICE":
        import sys
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import materials
        bpy.data.materials.remove(m)
        materials.office_window("OFFICE", 0.0 if a.day else 1.05)
        m = bpy.data.materials["OFFICE"]
        m.name = "@OFFICE"
        for q in m.node_tree.nodes:
            if q.type == "ATTRIBUTE" and q.attribute_type == "INSTANCER":
                q.attribute_type = "OBJECT"
        return m
    elif slot == "LITWIN" and not a.day:
        # The city's own room behind the glass, dealt by the copy.
        import sys
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import materials
        bpy.data.materials.remove(m)
        materials.lit_window("LITWIN", 3.2)
        m = bpy.data.materials["LITWIN"]
        m.name = "@LITWIN"
        for q in m.node_tree.nodes:
            if q.type == "ATTRIBUTE" and q.attribute_type == "INSTANCER":
                q.attribute_type = "OBJECT"
        return m
    elif slot == "LITWIN":
        # A room behind the pane: some dark, some lit warm or cool, brighter towards its ceiling, furniture as blurred shapes.
        uv, info = nodes.new("ShaderNodeUVMap"), nodes.new("ShaderNodeObjectInfo")
        sep = nodes.new("ShaderNodeSeparateXYZ")
        links.new(uv.outputs[0], sep.inputs[0])
        k = nodes.new("ShaderNodeMath"); k.operation = "MULTIPLY_ADD"
        links.new(sep.outputs[0], k.inputs[0]); k.inputs[1].default_value, k.inputs[2].default_value = 0.125, 0.5
        room = nodes.new("ShaderNodeMath"); room.operation = "FLOOR"
        links.new(k.outputs[0], room.inputs[0])
        both = nodes.new("ShaderNodeCombineXYZ")
        links.new(room.outputs[0], both.inputs[0]); links.new(info.outputs["Random"], both.inputs[1])
        rnd = nodes.new("ShaderNodeTexWhiteNoise")
        links.new(both.outputs[0], rnd.inputs[0])
        ramp = nodes.new("ShaderNodeValToRGB")
        e = ramp.color_ramp.elements
        ramp.color_ramp.interpolation = "CONSTANT"
        e[0].color, e[0].position = (.004, .007, .012, 1), 0.0
        e[1].color, e[1].position = (1, .52, .22, 1), 0.62
        for pos, c in ((.76, (.95, .72, .45, 1)), (.86, (.5, .75, 1, 1)), (.93, (.95, .2, .45, 1)), (.96, (1, .5, .2, 1))):
            q = e.new(pos); q.color = c
        links.new(rnd.outputs[0], ramp.inputs[0])
        shape = nodes.new("ShaderNodeTexNoise"); shape.inputs["Scale"].default_value = 1.6
        links.new(uv.outputs[0], shape.inputs["Vector"])
        up = nodes.new("ShaderNodeMath"); up.operation = "MULTIPLY"
        links.new(shape.outputs[0], up.inputs[0])
        rise = nodes.new("ShaderNodeMapRange"); rise.inputs[1].default_value, rise.inputs[2].default_value, rise.inputs[3].default_value = 0.2, 3.2, 0.35
        links.new(sep.outputs[1], rise.inputs[0]); links.new(rise.outputs[0], up.inputs[1])
        amt = nodes.new("ShaderNodeMath"); amt.operation = "MULTIPLY"; amt.inputs[1].default_value = 5.0 * night
        links.new(up.outputs[0], amt.inputs[0])
        links.new(ramp.outputs[0], b.inputs["Emission Color"]); links.new(amt.outputs[0], b.inputs["Emission Strength"])
        b.inputs["Base Color"].default_value = (.015, .025, .035, 1); b.inputs["Roughness"].default_value = 0.06
    elif slot == "NC_CLEAR":
        b.inputs["Base Color"].default_value = (.02, .03, .03, 1); b.inputs["Roughness"].default_value = 0.02; b.inputs["Alpha"].default_value = 0.14
    elif slot.startswith("NC_NEON_") or slot.startswith("NC_STRIP_"):
        c = NEON.get(slot.split("_")[2], (1, 1, 1))
        b.inputs["Base Color"].default_value = (*[.35 + .5 * x for x in c], 1); b.inputs["Roughness"].default_value = 0.25
        b.inputs["Emission Color"].default_value = (*c, 1); b.inputs["Emission Strength"].default_value = (22.0 if "NEON" in slot else 9.0) * night
    elif slot.startswith("NC_PRINT") and os.path.exists(os.path.join(a.kit, "textures", "T_NC_Print%s_BaseColor.png" % slot[-1])):
        sheet(m, "T_NC_Print%s_BaseColor.png" % slot[-1], b.inputs["Base Color"])
        sheet(m, "T_NC_Print%s_Emissive.png" % slot[-1], b.inputs["Emission Color"])
        b.inputs["Emission Strength"].default_value = 4.5 * night; b.inputs["Roughness"].default_value = 0.35
    elif slot in ("NC_SCREEN", "NC_HOLO"):
        pics = [os.path.join(a.screens, f) for f in sorted(os.listdir(a.screens))] if a.screens else []
        if pics:
            pass  # one picture a screen: advert()
        else:
            uv = nodes.new("ShaderNodeUVMap"); w = nodes.new("ShaderNodeTexNoise"); w.inputs["Scale"].default_value = 2.2
            r = nodes.new("ShaderNodeValToRGB"); r.color_ramp.elements[0].color = (.02, .03, .2, 1); r.color_ramp.elements[0].position = .38
            r.color_ramp.elements[1].color = (.05, .8, .9, 1); r.color_ramp.elements[1].position = .62
            links.new(uv.outputs[0], w.inputs["Vector"]); links.new(w.outputs[0], r.inputs[0]); links.new(r.outputs[0], b.inputs["Emission Color"])
        b.inputs["Base Color"].default_value = (.01, .01, .012, 1); b.inputs["Emission Strength"].default_value = 3.0 * night
    elif not old_material(m, slot, b, night):
        b.inputs["Base Color"].default_value = (.04, .06, .07, 1)
    return m


meshes = {}
KIT = {}
if a.older:
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import kit
    KIT = kit.all_pieces()


def model(name):
    if name in meshes:
        return meshes[name]
    path = os.path.join(a.kit, "pieces", name + ".glb")
    path = path if os.path.exists(path) else os.path.join(a.also, name + ".glb")
    out = []
    if os.path.exists(path):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        for o in [o for o in bpy.data.objects if o not in before]:
            if o.type == "MESH":
                if o.data.color_attributes and "Col" not in o.data.color_attributes:  # by this name materials.py asks for it; without it a surface is black
                    o.data.color_attributes[0].name = "Col"
                elif not o.data.color_attributes:
                    white = o.data.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
                    white.data.foreach_set("color", [1.0] * (4 * len(white.data)))
                for i, s in enumerate(o.material_slots):
                    o.data.materials[i] = material(slot_of(name, s.material.name.split(".")[0]) if "PRINT" in s.material.name else s.material.name)
                out.append((o.data, o.matrix_world.copy()))
            bpy.data.objects.remove(o)
    elif name in ("DX_Shell", "DX_Roof"):
        z0, z1 = (0.0, 1.0) if name == "DX_Shell" else (-0.3, 0.05)
        q = [(x, y, z) for z in (z0, z1) for x, y in ((-.5, -.5), (.5, -.5), (.5, .5), (-.5, .5))]
        me = bpy.data.meshes.new(name)
        me.from_pydata(q, [], [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
        uv = me.uv_layers.new()
        for l in me.loops:
            uv.data[l.index].uv = (q[l.vertex_index][0] * 20, (q[l.vertex_index][1] + q[l.vertex_index][2]) * 20)
        me.materials.append(material("FINISH"))
        from mathutils import Matrix
        out.append((me, Matrix()))
    elif name.split("_")[0] in ("AV", "CC", "ST", "PA", "DX", "SR") and a.older:
        make = KIT.get(name)
        try:
            o = make().build(name) if make else None
        except Exception as e:
            print("older piece", name, e); o = None
        if o:
            for i, s in enumerate(o.material_slots):
                o.data.materials[i] = material(s.material.name if s.material else "FINISH")
            from mathutils import Matrix
            out.append((o.data, Matrix()))
    meshes[name] = out
    return out


def advert(name, parts, turn):
    """The same screen with a picture of its own: 0 to 7 lie, 8 to 15 stand, the tickers have two strips."""
    wide = name in ("NC_Screen_Wide", "NC_Screen_Giant", "NC_Screen_Corner")
    pic = "ticker_%d.png" % (turn % 2) if name == "NC_Screen_Ticker" else "ad_%02d.jpg" % (turn % 8 + (0 if wide else 8))
    if (name, pic) not in meshes:
        out = []
        for data, own in parts:
            data = data.copy()
            for i, m in enumerate(data.materials):
                if m and m.name.split(".")[0].lstrip("@") in ("NC_SCREEN", "NC_HOLO"):
                    m = m.copy()
                    n = m.node_tree.nodes.new("ShaderNodeTexImage"); n.image = bpy.data.images.load(os.path.join(a.screens, pic), check_existing=True)
                    m.node_tree.links.new(n.outputs[0], m.node_tree.nodes["Principled BSDF"].inputs["Emission Color"])
                    data.materials[i] = m
            out.append((data, own))
        meshes[(name, pic)] = out
    return meshes[(name, pic)]


look = (at - eye).normalized()
count = 0
missing = {}
for key, rows in place["pieces"].items():   # models first: bringing one in gets slower with everything that stands already
    if any((Vector(r[:3]) - eye).length <= a.reach and ((Vector(r[:3]) - eye).length <= 40 or (Vector(r[:3]) - eye).normalized().dot(look) >= .25) for r in rows):
        model(key.split("@")[0])
for key, rows in place["pieces"].items():
    name = key.split("@")[0]
    for r in rows:
        d = Vector((r[0], r[1], r[2])) - eye
        if d.length > a.reach or (d.length > 40 and d.normalized().dot(look) < 0.25):
            continue
        parts = model(name)
        if not parts:
            missing[name] = missing.get(name, 0) + 1
            break
        if name.startswith(("NC_Screen", "NC_GlassMedia")) and a.screens:
            parts = advert(name, parts, random.Random("%s %.1f %.1f %.1f" % (name, *r[:3])).randrange(1 << 20))
        for data, own in parts:
            o = bpy.data.objects.new(name, data)
            o.rotation_euler = (math.radians(r[5]), math.radians(r[4]), math.radians(r[3]))
            o.location, o.scale = (r[0], r[1], r[2]), (r[6], r[7], r[8])
            o["seed"], o["style"], o["lit"], o["tone"], o["wear"] = (float(v) for v in r[9:14])
            bpy.context.view_layer.update() if False else None
            scene.collection.objects.link(o)
            count += 1

# The ground: the game's own surfaces, the roads as strips that know their width.
def strip(name, slot, pts, across=(0, 0), wide=0.0):
    me = bpy.data.meshes.new(name)
    me.from_pydata(pts, [], [(0, 1, 2, 3)])
    for key, vals in (("across", (across[0], across[0], across[1], across[1])), ("wide", (wide,) * 4)):
        me.attributes.new(key, "FLOAT", "POINT").data.foreach_set("value", vals)
    me.materials.append(material(slot))
    scene.collection.objects.link(bpy.data.objects.new(name, me))


H = 1500
strip("base", place["base"], [(-H, -H, -.004), (H, -H, -.004), (H, H, -.004), (-H, H, -.004)])
for r in place["ribbons"]:
    paved = r["material"] in ("commons", "paving")
    for p, q in zip(r["points"], r["points"][1:]):
        p, q = Vector((*p, 0)), Vector((*q, 0))
        d = (q - p).normalized(); h = r["width"] / 2; out = 0 if paved else h
        p, q, n = p - d * out, q + d * out, Vector((-d.y, d.x, 0)) * h
        z = Vector((0, 0, .001 + .0003 * r.get("order", 0) + (.015 if paved else 0)))
        strip("road", "LANE" if paved else r["material"].upper(), [p - n + z, q - n + z, q + n + z, p + n + z], (-h, h), r["width"])

if not a.day:
    near = sorted([l for l in place["lights"] if eye.z < 9.5 or l[2] > 8.0], key=lambda l: (Vector(l[:3]) - eye).length)[:90]
    for l in near:
        q = bpy.data.lights.new("l", "POINT")
        q.energy, q.shadow_soft_size = l[4] * (6.0 if l[5] == "neon" else 2.2), 0.25
        q.color = [(1, .1, .45), (1, .38, .06), (.1, .85, 1), (.5, .14, 1), (1, .08, .06)][min(4, max(0, int((l[3] - 3000) / 1000)))] if l[5] == "neon" else (.75, .88, 1) if l[5] == "tube" else (1, .68, .38)
        o = bpy.data.objects.new("l", q); o.location = l[:3]; scene.collection.objects.link(o)

w = bpy.data.worlds.new("w"); scene.world = w; w.use_nodes = True
bg = w.node_tree.nodes["Background"]
if a.day:
    sky = w.node_tree.nodes.new("ShaderNodeTexSky"); sky.sun_elevation = math.radians(42); sky.sun_rotation = 0.8
    w.node_tree.links.new(sky.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = 0.12
else:
    bg.inputs[0].default_value, bg.inputs[1].default_value = (.02, .022, .05, 1), .8
cam = bpy.data.cameras.new("c"); co = bpy.data.objects.new("c", cam); scene.collection.objects.link(co)
co.location, co.rotation_euler = eye, look.to_track_quat("-Z", "Y").to_euler()
cam.angle, cam.clip_end = math.radians(a.fov), 3000
scene.camera = co
scene.render.engine = "CYCLES"
c = scene.cycles
c.device, c.samples, c.use_denoising, c.max_bounces, c.transparent_max_bounces, c.sample_clamp_indirect = "CPU", a.samples, True, 5, 10, 4.0
c.use_adaptive_sampling, c.adaptive_threshold = True, 0.03
scene.render.threads_mode, scene.render.threads = "FIXED", a.threads
scene.render.resolution_x, scene.render.resolution_y = (int(v) for v in a.size.split("x"))
scene.view_settings.view_transform = "AgX"; scene.view_settings.exposure = 0.7 if a.day else 1.45
# Haze that grows with distance, and glow round what is bright.
scene.view_layers[0].use_pass_mist = True
scene.world.mist_settings.start, scene.world.mist_settings.depth = 15, 420
scene.render.filepath = a.out
print("objects", count, "left out:", dict(sorted(missing.items())), flush=True)
bpy.ops.render.render(write_still=True)
