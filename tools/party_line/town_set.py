"""A bit of the Party Line's town to show things in: its wall with cables and telephones, trodden mud, the sky, one of its linemen."""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

from flesh import N

KIT = SHEETS = SCANS = None                               # folders: the town's pieces, their picture sheets, the scans


def use(kit, sheets, scans):
    global KIT, SHEETS, SCANS
    KIT, SHEETS, SCANS = kit, sheets, scans


def link(name, me):
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


SHEET = {}


def sheet(name):
    if name not in SHEET:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        t = m.node_tree
        p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")
        f = os.path.join(SHEETS, f"T_{name}_")
        if os.path.exists(f + "BaseColor.png"):
            def tex(part, data):
                n = t.nodes.new("ShaderNodeTexImage")
                n.image = bpy.data.images.load(f + part + ".png", check_existing=True)
                if data:
                    n.image.colorspace_settings.name = "Non-Color"
                return n.outputs[0]
            t.links.new(tex("BaseColor", False), p.inputs["Base Color"])
            s = t.nodes.new("ShaderNodeSeparateColor")
            t.links.new(tex("ORM", True), s.inputs[0])
            t.links.new(s.outputs[1], p.inputs["Roughness"])
            t.links.new(s.outputs[2], p.inputs["Metallic"])
            nm = t.nodes.new("ShaderNodeNormalMap")
            t.links.new(tex("Normal", True), nm.inputs["Color"])
            t.links.new(nm.outputs[0], p.inputs["Normal"])
        SHEET[name] = m
    return SHEET[name]


def piece(name, x, y, z=0.0, yaw=0.0):
    had = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(KIT, name, name + ".glb"))
    root = link(name, None)
    for o in [o for o in bpy.data.objects if o not in had and o is not root]:
        if o.parent is None:
            o.parent = root
        if o.type == "MESH":
            for i, m in enumerate(o.data.materials):
                o.data.materials[i] = sheet(m.name.split(".")[0])
    root.location, root.rotation_euler = (x, y, z), (0, 0, math.radians(yaw))
    return root


def street(clear=False):
    """The ground, and the wall behind. `clear`: nothing lies about where something is to run."""
    bpy.ops.mesh.primitive_plane_add(size=60)
    ground = bpy.context.object
    if KIT:
        t = os.path.join(SCANS, "t", "brown_mud_dry_")
        n = N("mud")
        s = n.new("ShaderNodeVectorMath", Vector=n.at)
        s.operation = "SCALE"
        s.inputs["Scale"].default_value = 0.42

        def tex(part, data):
            i = n.new("ShaderNodeTexImage", Vector=s.outputs[0])
            i.image = bpy.data.images.load(t + part + ".jpg")
            if data:
                i.image.colorspace_settings.name = "Non-Color"
            return i.outputs[0]
        arm = n.new("ShaderNodeSeparateColor", Color=tex("arm", True))
        nm = n.new("ShaderNodeNormalMap", Color=tex("nor_gl", True), Strength=1.4)
        ground.data.materials.append(n.set(Base_Color=n.mix(1.0, tex("Diffuse", False), (0.72, 0.68, 0.64), "MULTIPLY"), Roughness=arm.outputs[1], Normal=nm.outputs[0]))
        row = ["LR_WallTar_C", "LR_WallTar_A", "LR_WallTar_W", "LR_WallTar_B", "LR_WallTar_A", "LR_WallTile_B", "LR_WallTile_W", "LR_WallTile_A", "LR_WallTile_C", "LR_WallTar_D", "LR_WallTar_A"]
        for i, name in enumerate(row):
            piece(name, -5 + i, 3.2)
            if name.endswith("Tar_A"):
                piece("LR_Hang_Cables", -5 + i, 3.2)
            piece("LR_Awn_Lead", -5 + i, 3.2) if i in (5, 6, 7) else None
        piece("LR_Hang_Phones", 1.98, 3.2)
        piece("TW_LinePole", -2.5, 2.3, 0, 20)
        piece("TW_CableDrum", 2.9, 2.0, 0, 50)
        piece("LR_Foot_Coil", -4.0, 3.2)
        piece("LR_Foot_Pots", 0.0, 3.2)
        for i in range(0 if clear else 9):
            piece(("LR_G_Cable", "LR_G_Offcuts", "LR_G_Pots")[i % 3], -3.4 + 0.83 * i, 1.6 - 1.9 * ((i * 0.618) % 1), 0.004, i * 77)
    return ground


def man(at=(1.70, -0.25, 0), yaw=-30, gear=True):
    """A person for size. `gear`: one of the linemen, with his headset and pack."""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mocap/pair"))
    import body as M
    import rend
    rend.sc = bpy.context.scene
    b = M.body(h=1.0, skin="middleage_lightskinned_male_diffuse2.png", hair="short04", clothes=["male_worksuit01"], shoes="shoes05", gender=1, muscle=.5, weight=.45, height=.5, prop=.5, cup=.4)
    names = M.BONES

    def under(top):
        out = [top]
        for i, q in enumerate(M.PAR):
            if q >= 0 and names[q] in out:
                out.append(names[i])
        return [names.index(q) for q in out]
    for s, sg in (("l", 1), ("r", -1)):
        o = Vector(b["head"][names.index("upperarm_" + s)])
        d = Vector(b["head"][names.index("lowerarm_" + s)]) - o
        turn = np.array(Matrix.Rotation(sg * (math.radians(78) - math.atan2(-d.z, abs(d.x))), 3, "Y"))
        for p in b["parts"]:
            q = p["W"][:, under("upperarm_" + s)].sum(1)[:, None]
            p["v"] = p["v"] * (1 - q) + ((p["v"] - np.array(o)) @ turn.T + np.array(o)) * q
    fig = rend.Fig(b)
    root = link("man", None)
    for o in fig.o:
        o.parent = root
        if "suit" in o.name:
            n = o.data.materials[0].node_tree
            p = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED")
            h = n.nodes.new("ShaderNodeHueSaturation")
            h.inputs["Saturation"].default_value, h.inputs["Value"].default_value = 0.15, 0.16
            n.links.new(p.inputs["Base Color"].links[0].from_socket, h.inputs["Color"])
            n.links.new(h.outputs[0], p.inputs["Base Color"])
    j = b["head"]
    for name, spot in (("Apparel_LineSet", Vector(j[names.index("head")])), ("Apparel_LinePack", Vector(j[names.index("spine_03")]) + Vector((0, 0.06, 0.16)))) if gear else ():
        piece(name, *spot).parent = root
    root.location, root.rotation_euler = at, (0, 0, math.radians(yaw))
    return root


def sky(turn):
    W = bpy.data.worlds.new("w")
    bpy.context.scene.world = W
    W.use_nodes = True
    bg = next(n for n in W.node_tree.nodes if n.type == "BACKGROUND")
    if SCANS:
        e = W.node_tree.nodes.new("ShaderNodeTexEnvironment")
        e.image = bpy.data.images.load(os.path.join(SCANS, "h", "kloofendal_48d_partly_cloudy_puresky.hdr"))
        m, c = W.node_tree.nodes.new("ShaderNodeMapping"), W.node_tree.nodes.new("ShaderNodeTexCoord")
        m.inputs["Rotation"].default_value = (0, 0, math.radians(turn))
        W.node_tree.links.new(c.outputs["Generated"], m.inputs[0])
        W.node_tree.links.new(m.outputs[0], e.inputs[0])
        W.node_tree.links.new(e.outputs[0], bg.inputs[0])
