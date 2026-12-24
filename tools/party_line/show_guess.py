"""Pictures of the Guess: python3 tools/party_line/show_guess.py <Guess.npz> out.jpg "eye" "look" lens WxH samples [--kit <kit> --sheets <sheets> --scans <scans>] [--person]
With --kit it stands in the Party Line's town, beside one of its own linemen for size (tools/mocap/pair/setup.sh first)."""
import argparse
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

P = argparse.ArgumentParser()
P.add_argument("npz"), P.add_argument("out"), P.add_argument("eye"), P.add_argument("look")
P.add_argument("lens", type=float), P.add_argument("size"), P.add_argument("samples", type=int)
for a in ("--kit", "--sheets", "--scans"):
    P.add_argument(a)
P.add_argument("--person", action="store_true")
P.add_argument("--turn", type=float, default=0)
P.add_argument("--exposure", type=float, default=0)
P.add_argument("--stop", type=float, default=0)
A = P.parse_args()
G = np.load(A.npz)
bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene


def link(name, me):
    o = bpy.data.objects.new(name, me)
    SC.collection.objects.link(o)
    return o


def mesh(name, p, f, mat, attrs=()):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], [[i for i in q if i >= 0] for q in f.tolist()])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for k in attrs:
        me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", G[k].astype(np.float32))
    me.materials.append(mat)
    return link(name, me)


class N:
    """Shader nodes by hand."""
    def __init__(self, name):
        self.m = bpy.data.materials.new(name)
        self.m.use_nodes = True
        self.t = self.m.node_tree
        self.p = next(n for n in self.t.nodes if n.type == "BSDF_PRINCIPLED")
        self.at = self.new("ShaderNodeNewGeometry").outputs["Position"]

    def new(self, kind, **v):
        n = self.t.nodes.new(kind)
        for k, x in v.items():
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, n.inputs[k])
            else:
                n.inputs[k].default_value = x
        return n

    def attr(self, k):
        n = self.t.nodes.new("ShaderNodeAttribute")
        n.attribute_name = k
        return n.outputs["Fac"]

    def math(self, what, a, b=0.0, c=0.0):
        n = self.t.nodes.new("ShaderNodeMath")
        n.operation = what
        for i, x in enumerate((a, b, c)):
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, n.inputs[i])
            else:
                n.inputs[i].default_value = x
        return n.outputs[0]

    def noise(self, scale, detail=4.0, rough=0.6, stretch=None):
        at = self.at
        if stretch:
            n = self.t.nodes.new("ShaderNodeVectorMath")
            n.operation = "MULTIPLY"
            n.inputs[1].default_value = stretch
            self.t.links.new(at, n.inputs[0])
            at = n.outputs[0]
        return self.new("ShaderNodeTexNoise", Vector=at, Scale=scale, Detail=detail, Roughness=rough).outputs[0]

    def cells(self, scale, what="DISTANCE_TO_EDGE"):
        n = self.t.nodes.new("ShaderNodeTexVoronoi")
        n.feature = what
        n.inputs["Scale"].default_value = scale
        self.t.links.new(self.at, n.inputs["Vector"])
        return n.outputs[0]

    def ramp(self, f, *stops):
        n = self.t.nodes.new("ShaderNodeValToRGB")
        self.t.links.new(f, n.inputs[0])
        e = n.color_ramp.elements
        while len(e) < len(stops):
            e.new(0.5)
        for q, (at, c) in zip(e, stops):
            q.position, q.color = at, (*c, 1) if isinstance(c, tuple) else (c, c, c, 1)
        return n.outputs[0]

    def mix(self, f, a, b, how="MIX"):
        n = self.t.nodes.new("ShaderNodeMix")
        n.data_type, n.blend_type = "RGBA", how
        for i, x in ((0, f), (6, a), (7, b)):
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, n.inputs[i])
            else:
                n.inputs[i].default_value = (*x, 1) if isinstance(x, tuple) else x
        return n.outputs[2]

    def bump(self, h, far, strength, normal=None):
        n = self.new("ShaderNodeBump", Height=h, Distance=far, Strength=strength)
        if normal is not None:
            self.t.links.new(normal, n.inputs["Normal"])
        return n.outputs[0]

    def set(self, **v):
        for k, x in v.items():
            k = k.replace("_", " ")
            if isinstance(x, bpy.types.NodeSocket):
                self.t.links.new(x, self.p.inputs[k])
            else:
                self.p.inputs[k].default_value = x
        return self.m


def skin():
    """It has been told of people's skin too, and used all it heard: three people's colours run into one another."""
    n = N("skin")
    who = n.noise(1.7, 3.0, 0.55)
    base = n.ramp(who, (0.38, (0.17, 0.085, 0.050)), (0.45, (0.34, 0.185, 0.115)), (0.53, (0.50, 0.315, 0.215)), (0.62, (0.56, 0.385, 0.285)))
    blot = n.noise(9, 6, 0.65)
    base = n.mix(n.ramp(blot, (0.46, 0.0), (0.74, 0.55)), base, (0.36, 0.125, 0.085))
    base = n.mix(n.ramp(n.noise(26, 5, 0.7), (0.34, 0.8), (0.56, 0.0)), base, (0.34, 0.24, 0.21), "MULTIPLY")
    base = n.mix(n.ramp(n.noise(5, 5, 0.6), (0.40, 0.75), (0.60, 0.0)), base, (0.52, 0.44, 0.42), "MULTIPLY")
    base = n.mix(n.math("MULTIPLY", n.attr("red"), n.math("ADD", 0.25, n.math("MULTIPLY", blot, 0.75))), base, (0.40, 0.115, 0.075))
    base = n.mix(n.math("MULTIPLY", n.attr("ear"), 0.22), base, (0.50, 0.175, 0.12))
    base = n.mix(n.ramp(n.cells(210, "F1"), (0.0, 0.42), (0.22, 0.0)), base, (0.17, 0.075, 0.05))                    # freckles and pores
    base = n.mix(n.ramp(n.attr("lips"), (0.35, 0.0), (0.85, 0.85)), base, (0.33, 0.075, 0.062))
    base = n.mix(n.ramp(n.attr("mouth"), (0.25, 0.0), (0.75, 1.0)), base, (0.115, 0.012, 0.010))
    base = n.mix(n.ramp(n.attr("tongue"), (0.45, 0.0), (0.72, 1.0)), base, n.ramp(n.noise(130, 3), (0.40, (0.40, 0.105, 0.10)), (0.62, (0.58, 0.24, 0.215))))
    dirt = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]
    dirt = n.math("SUBTRACT", n.math("ADD", 0.50, n.math("MULTIPLY", n.noise(14, 6), 0.55)), n.math("MULTIPLY", dirt, 3.2))
    base = n.mix(n.ramp(dirt, (0.15, 0.0), (0.65, 0.88)), base, (0.105, 0.070, 0.045))                               # it walks on its fingertips
    fine = n.bump(n.cells(340), 0.0009, 0.55)
    fine = n.bump(n.noise(75, 5, 0.65, (1, 1, 2.2)), 0.0045, 0.60, fine)
    fine = n.bump(n.cells(95), 0.0011, 0.38, fine)
    fine = n.bump(n.noise(22, 4), 0.014, 0.42, fine)
    wet = n.ramp(n.attr("wet"), (0.25, 0.0), (0.85, 1.0))
    rough = n.math("SUBTRACT", n.math("ADD", 0.46, n.math("MULTIPLY", n.noise(60, 4), 0.20)), n.math("MULTIPLY", wet, 0.42))
    n.p.subsurface_method = "RANDOM_WALK"
    return n.set(Base_Color=base, Roughness=rough, Normal=fine, Subsurface_Weight=0.4, Subsurface_Radius=(1.0, 0.32, 0.17), Subsurface_Scale=0.010, Coat_Weight=n.math("MULTIPLY", wet, 0.8), Coat_Roughness=0.08)


def hard(name):
    n = N(name)
    if name == "nail":
        return n.set(Base_Color=n.ramp(n.noise(60, 5, 0.6, (1, 1, 0.2)), (0.35, (0.33, 0.20, 0.12)), (0.65, (0.62, 0.44, 0.30))), Roughness=0.28, Normal=n.bump(n.noise(190, 2, 0.5, (1, 1, 0.15)), 0.0006, 0.5), Subsurface_Weight=0.3, Subsurface_Scale=0.004)
    if name == "tooth":
        return n.set(Base_Color=n.ramp(n.noise(70, 5, 0.6), (0.33, (0.36, 0.22, 0.095)), (0.62, (0.78, 0.67, 0.47))), Roughness=0.16, Normal=n.bump(n.noise(260, 3), 0.0005, 0.35), Subsurface_Weight=0.35, Subsurface_Scale=0.004, Coat_Weight=0.7)
    if name == "brass":
        old = n.ramp(n.noise(46, 6, 0.7), (0.40, 0.0), (0.58, 1.0))
        return n.set(Base_Color=n.mix(old, (0.085, 0.052, 0.022), (0.62, 0.40, 0.15)), Metallic=1.0, Roughness=n.math("SUBTRACT", 0.50, n.math("MULTIPLY", old, 0.24)), Normal=n.bump(n.noise(160, 4), 0.0006, 0.4))
    if name == "hair":
        return n.set(Base_Color=n.ramp(n.noise(30), (0.4, (0.020, 0.013, 0.010)), (0.6, (0.16, 0.13, 0.11))), Roughness=0.45)
    wave = n.t.nodes.new("ShaderNodeTexWave")
    wave.inputs["Scale"].default_value = 90
    n.t.links.new(n.at, wave.inputs["Vector"])
    return n.set(Base_Color=n.mix(wave.outputs[1], (0.09, 0.05, 0.03), (0.30, 0.21, 0.12)), Roughness=0.9, Normal=n.bump(wave.outputs[1], 0.0012, 0.8))


body = mesh("skin", G["P"], G["F"], skin(), ("red", "wet", "tongue", "mouth", "ear", "lips"))
for k in ("nail", "tooth", "brass", "cord", "hair"):
    mesh(k, G[k + "_P"], G[k + "_F"], hard(k))

# ---- where it stands ----
SHEET = {}


def sheet(name):
    if name not in SHEET:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        t = m.node_tree
        p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")
        f = os.path.join(A.sheets, f"T_{name}_")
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
    bpy.ops.import_scene.gltf(filepath=os.path.join(A.kit, name, name + ".glb"))
    root = link(name, None)
    for o in [o for o in bpy.data.objects if o not in had and o is not root]:
        if o.parent is None:
            o.parent = root
        if o.type == "MESH":
            for i, m in enumerate(o.data.materials):
                o.data.materials[i] = sheet(m.name.split(".")[0])
    root.location, root.rotation_euler = (x, y, z), (0, 0, math.radians(yaw))
    return root


bpy.ops.mesh.primitive_plane_add(size=60)
ground = bpy.context.object
if A.kit:
    t = os.path.join(A.scans, "t", "brown_mud_dry_")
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
    for i in range(9):
        piece(("LR_G_Cable", "LR_G_Offcuts", "LR_G_Pots")[i % 3], -3.4 + 0.83 * i, 1.6 - 1.9 * ((i * 0.618) % 1), 0.004, i * 77)
if A.person:
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mocap/pair"))
    import body as M
    import rend
    rend.sc = SC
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
    for name, at in (("Apparel_LineSet", Vector(j[names.index("head")])), ("Apparel_LinePack", Vector(j[names.index("spine_03")]) + Vector((0, 0.06, 0.16)))):
        piece(name, *at).parent = root
    root.location, root.rotation_euler = (1.70, -0.25, 0), (0, 0, math.radians(-30))

W = bpy.data.worlds.new("w")
SC.world = W
W.use_nodes = True
bg = next(n for n in W.node_tree.nodes if n.type == "BACKGROUND")
if A.scans:
    e = W.node_tree.nodes.new("ShaderNodeTexEnvironment")
    e.image = bpy.data.images.load(os.path.join(A.scans, "h", "kloofendal_48d_partly_cloudy_puresky.hdr"))
    m, c = W.node_tree.nodes.new("ShaderNodeMapping"), W.node_tree.nodes.new("ShaderNodeTexCoord")
    m.inputs["Rotation"].default_value = (0, 0, math.radians(A.turn))
    W.node_tree.links.new(c.outputs["Generated"], m.inputs[0])
    W.node_tree.links.new(m.outputs[0], e.inputs[0])
    W.node_tree.links.new(e.outputs[0], bg.inputs[0])
cam = bpy.data.cameras.new("c")
cam.lens = A.lens
co = link("c", cam)
eye, look = Vector(eval(A.eye)), Vector(eval(A.look))
co.location, co.rotation_euler = eye, (look - eye).to_track_quat("-Z", "Y").to_euler()
if A.stop:
    cam.dof.use_dof, cam.dof.focus_distance, cam.dof.aperture_fstop = True, (look - eye).length, A.stop
SC.camera = co
SC.render.engine, SC.cycles.samples, SC.cycles.use_denoising = "CYCLES", A.samples, True
SC.render.resolution_x, SC.render.resolution_y = (int(q) for q in A.size.split("x"))
SC.view_settings.view_transform, SC.view_settings.look, SC.view_settings.exposure = "AgX", "AgX - Medium High Contrast", A.exposure
SC.render.image_settings.file_format, SC.render.image_settings.quality, SC.render.filepath = "JPEG", 93, A.out
bpy.ops.render.render(write_still=True)
