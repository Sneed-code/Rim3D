"""The game's files from longnoon.py's three models: the skin and the eyes keep their own sheets, everything else is baked on to one."""
import os

import bpy
import numpy as np

KEEP = ("LongnoonSkin", "LongnoonEye")


def one(objects):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objects:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]


def bake(o, name, out, size):
    """All of o's materials on one sheet: colour, roughness and metal, bumps."""
    s = bpy.context.scene
    s.render.engine, s.cycles.device, s.cycles.samples = "CYCLES", "CPU", 1
    s.render.bake.margin = 6
    one([o])
    old = [u.name for u in o.data.uv_layers]
    new = o.data.uv_layers.new(name="Sheet")
    o.data.uv_layers.active = new
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=.0006, area_weight=.2)
    bpy.ops.uv.pack_islands(margin=.0008, rotate=True)
    bpy.ops.object.mode_set(mode="OBJECT")
    made = {}
    for kind in ("Color", "ORM", "Normal"):
        im = bpy.data.images.new(f"T_{name}_{kind}", size, size)
        im.colorspace_settings.name = "sRGB" if kind == "Color" else "Non-Color"
        made[kind] = im
        undo = []
        for m in o.data.materials:
            nt = m.node_tree
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = im
            nt.nodes.active = t
            b = nt.nodes["Principled BSDF"]
            surface = nt.nodes["Material Output"].inputs["Surface"]
            if kind != "Normal":
                e = nt.nodes.new("ShaderNodeEmission")
                if kind == "Color":
                    src, val = b.inputs["Base Color"], None
                    if src.is_linked:
                        nt.links.new(src.links[0].from_socket, e.inputs[0])
                    else:
                        e.inputs[0].default_value = src.default_value
                else:
                    c = nt.nodes.new("ShaderNodeCombineColor")
                    c.inputs[0].default_value = 1
                    r = b.inputs["Roughness"]
                    if r.is_linked:
                        nt.links.new(r.links[0].from_socket, c.inputs[1])
                    else:
                        c.inputs[1].default_value = r.default_value
                    c.inputs[2].default_value = b.inputs["Metallic"].default_value
                    nt.links.new(c.outputs[0], e.inputs[0])
                    undo.append((nt, c))
                nt.links.new(e.outputs[0], surface)
                undo.append((nt, e))
            undo.append((nt, t))
        bpy.ops.object.bake(type="NORMAL" if kind == "Normal" else "EMIT")
        for m in o.data.materials:
            nt = m.node_tree
            nt.links.new(nt.nodes["Principled BSDF"].outputs[0], nt.nodes["Material Output"].inputs["Surface"])
        for nt, x in undo:
            nt.nodes.remove(x)
        im.filepath_raw, im.file_format = f"{out}/T_{name}_{kind}.png", "PNG"
        im.save()
    for n in old:
        o.data.uv_layers.remove(o.data.uv_layers[n])
    o.data.uv_layers["Sheet"].name = "uv"
    while o.data.color_attributes:
        o.data.color_attributes.remove(o.data.color_attributes[0])
    o.data.materials.clear()
    o.data.materials.append(sheet(name, made))
    o.data.polygons.foreach_set("material_index", np.zeros(len(o.data.polygons), "i4"))


def sheet(name, made):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    b = n["Principled BSDF"]
    for kind, im in made.items():
        t = n.new("ShaderNodeTexImage")
        t.image = im
        if kind == "Color":
            l.new(t.outputs[0], b.inputs["Base Color"])
        elif kind == "ORM":
            sp = n.new("ShaderNodeSeparateColor")
            l.new(t.outputs[0], sp.inputs[0])
            l.new(sp.outputs[1], b.inputs["Roughness"])
            l.new(sp.outputs[2], b.inputs["Metallic"])
        else:
            q = n.new("ShaderNodeNormalMap")
            l.new(t.outputs[0], q.inputs["Color"])
            l.new(q.outputs[0], b.inputs["Normal"])
    return m


def export(out, models):
    chip = None
    for name in ("LongnoonHead", "LongnoonChip", "LongnoonSlot"):
        o = models[name]
        o.location = (0, 0, 0)
        for q in bpy.data.objects:
            q.hide_render = q is not o
        parts = [o]
        if name == "LongnoonHead":
            one([o])
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="DESELECT")
            for i, m in enumerate(o.data.materials):
                if m.name in KEEP:
                    o.active_material_index = i
                    bpy.ops.object.material_slot_select()
            bpy.ops.mesh.separate(type="SELECTED")
            bpy.ops.object.mode_set(mode="OBJECT")
            parts = [q for q in bpy.context.selected_objects]
            rest = next(q for q in parts if not any(q.data.materials[p.material_index].name in KEEP for p in q.data.polygons[:1]))
            kept = next(q for q in parts if q is not rest)
            for q in (rest, kept):
                one([q])
                bpy.ops.object.material_slot_remove_unused()
            rest.hide_render = False
            kept.hide_render = True
            bake(rest, "LongnoonBits", out, 4096)
            one([kept, rest])
            bpy.ops.object.join()
            o = bpy.context.view_layer.objects.active
            o.name = o.data.name = name
        else:
            bake(o, name, out, 2048)
        o.hide_render = False
        one([o])
        os.makedirs(f"{out}/{name}", exist_ok=True)
        p = f"{out}/{name}/{name}.glb"
        bpy.ops.export_scene.gltf(filepath=p, use_selection=True, export_format="GLB", export_image_format="AUTO", export_yup=True)
        print("EXPORT", name, len(o.data.polygons), "faces", [m.name for m in o.data.materials], os.path.getsize(p) // 2 ** 20, "MB", flush=True)
    bpy.ops.wm.save_as_mainfile(filepath=f"{out}/longnoon_game.blend")
