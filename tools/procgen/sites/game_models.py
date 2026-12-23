"""The game's own models in the preview pictures (render_sites.py), with the same surfaces the game gives them.

The GLBs are looked for in RIM_GLB (one folder per model, as in Rim3D_Codex; tools/site_pieces/build.py writes the SX_ ones in
the same way) and the two shared wear sheets in RIM_WEAR (tools/prop_detail.py). The material sums here are those of
game/Source/Rim3DEditor/PropMaterials.h, node by node: change both together.
"""
import json
import math
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "render"))
import assetlib as A  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

GLB = os.environ.get("RIM_GLB", "/work/codexsrc")
WEAR = os.environ.get("RIM_WEAR", "/work/pd")
# WearAmount and DirtAmount in the game's materials. These pictures show old places, so both stand where assets/micro_surfaces.json
# puts old things; 0.4 and 0.12 are what everything else starts with.
AMOUNT = float(os.environ.get("RIM_WEAR_AMOUNT", "0.75"))
DIRT = float(os.environ.get("RIM_DIRT_AMOUNT", "0.75"))
_models = {}


def have(name):
    return os.path.exists(os.path.join(GLB, name, f"{name}.glb"))


def looks(path):
    with open(path, "rb") as f:
        head = f.read(20)
        doc = json.loads(f.read(struct.unpack("<I", head[12:16])[0]))
    out = {}
    for m in doc.get("materials", []):
        mode, name = m.get("alphaMode", "OPAQUE"), m.get("name", "")
        out[name] = "Solid" if mode == "OPAQUE" else "Cutout" if mode == "MASK" else "Decal" if name == "SX_Stains" else "Fluid" if "fluid" in name.lower() else "Glass"
    return out


def picture(sock):
    stack, seen = [sock], set()
    while stack:
        for l in stack.pop().links:
            n = l.from_node
            if n in seen:
                continue
            seen.add(n)
            if n.type == "TEX_IMAGE" and n.image:
                return n.image
            stack += [i for i in n.inputs if i.is_linked]
    return None


class Surface(A.Nodes):
    """The shared part of all looks: the model's own maps, and where the wear sheets lie."""

    def __init__(self, mat, worn=True):
        p = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        maps = {k: picture(p.inputs[s]) for k, s in (("base", "Base Color"), ("rough", "Roughness"), ("normal", "Normal"), ("glow", "Emission Color"))}
        plain = {s: (tuple(p.inputs[s].default_value)[:3] if s == "Base Color" else p.inputs[s].default_value) for s in ("Base Color", "Roughness", "Metallic", "Alpha")}
        super().__init__(mat)
        geo = self.new("ShaderNodeNewGeometry")
        self.pos, self.nrm, self.point = geo.outputs["Position"], geo.outputs["Normal"], geo.outputs["Pointiness"]
        self.base, self.alpha = plain["Base Color"], plain["Alpha"]
        if maps["base"]:
            n = self.new("ShaderNodeTexImage", image=maps["base"])
            maps["base"].alpha_mode = "CHANNEL_PACKED"
            self.base, self.alpha = n.outputs[0], n.outputs[1]
        self.ao, self.rough, self.metal = 1.0, plain["Roughness"], plain["Metallic"]
        if maps["rough"]:
            s = self.new("ShaderNodeSeparateColor")
            n = self.new("ShaderNodeTexImage", image=maps["rough"])
            maps["rough"].colorspace_settings.name = "Non-Color"
            self.link(n.outputs[0], s.inputs[0])
            self.ao, self.rough, self.metal = s.outputs
        self.normal = None
        if maps["normal"]:
            n = self.new("ShaderNodeTexImage", image=maps["normal"])
            maps["normal"].colorspace_settings.name = "Non-Color"
            nm = self.new("ShaderNodeNormalMap")
            self.link(n.outputs[0], nm.inputs["Color"])
            self.normal = nm.outputs[0]
        self.glow = self.new("ShaderNodeTexImage", image=maps["glow"]).outputs[0] if maps["glow"] else None
        if worn:
            self.w = self.sheet("T_PropWear.png", 1 / 1.1)
            self.hand = self.sheet("T_PropWear.png", 1 / 0.31, 0.37)[1]
            self.g = self.sheet("T_PropGrain.png", 1 / 0.7, 0.13)

    def sheet(self, name, scale, shift=0.0):
        m = self.new("ShaderNodeMapping")
        m.inputs["Scale"].default_value = (scale,) * 3
        m.inputs["Location"].default_value = (shift,) * 3
        self.link(self.pos, m.inputs["Vector"])
        i = A.image(os.path.join(WEAR, name), True)
        i.alpha_mode = "CHANNEL_PACKED"
        t = self.new("ShaderNodeTexImage", image=i, projection="BOX", projection_blend=0.03)
        self.link(m.outputs[0], t.inputs[0])
        s = self.new("ShaderNodeSeparateColor")
        self.link(t.outputs[0], s.inputs[0])
        return [*s.outputs, t.outputs[1]]

    # Sums, short enough to read beside the HLSL.
    def mul(self, *v):
        out = v[0]
        for x in v[1:]:
            out = self.math("MULTIPLY", out, x)
        return out

    def add(self, *v):
        out = v[0]
        for x in v[1:]:
            out = self.math("ADD", out, x)
        return out

    def sat(self, v):
        return self.math("ADD", v, 0.0, True)

    def inv(self, v):
        return self.math("SUBTRACT", 1.0, v)

    def smooth(self, lo, hi, v):
        n = self.new("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP")
        n.inputs["From Min"].default_value, n.inputs["From Max"].default_value = lo, hi
        self.link(v, n.inputs["Value"])
        return n.outputs[0]

    def lerp(self, a, b, t):
        return self.add(self.mul(a, self.inv(t)), self.mul(b, t))

    def shader(self, base, rough, metal=0.0, normal=None):
        p = self.new("ShaderNodeBsdfPrincipled")
        for s, v in (("Base Color", base), ("Roughness", rough), ("Metallic", metal)):
            if isinstance(v, tuple):
                p.inputs[s].default_value = (*v, 1)
            elif isinstance(v, (int, float)):
                p.inputs[s].default_value = v
            else:
                self.link(v, p.inputs[s])
        if normal is not None:
            self.link(normal, p.inputs["Normal"])
        return p

    def through(self, solid, opacity, tint=(1, 1, 1)):
        t = self.new("ShaderNodeBsdfTransparent")
        if isinstance(tint, tuple):
            t.inputs[0].default_value = (*tint, 1)
        else:
            self.link(tint, t.inputs[0])
        m = self.new("ShaderNodeMixShader")
        if isinstance(opacity, (int, float)):
            m.inputs[0].default_value = opacity
        else:
            self.link(opacity, m.inputs[0])
        self.link(t.outputs[0], m.inputs[1])
        self.link(solid, m.inputs[2])
        self.link(m.outputs[0], self.out.inputs[0])


def solid(mat, cut):
    n = Surface(mat)
    w, g, amount = n.w, n.g, AMOUNT
    metal = n.sat(n.add(n.metal, 0.0))
    sep = n.new("ShaderNodeSeparateXYZ")
    n.link(n.nrm, sep.inputs[0])
    wall = n.inv(n.smooth(0.5, 0.8, sep.outputs[2]))
    up = n.math("GREATER_THAN", sep.outputs[2], 0.0)
    bend = n.smooth(0.52, 0.6, n.point)
    dirt = n.add(n.mul(n.sat(n.mul(n.inv(n.ao), 2.2)), n.add(0.45, n.mul(w[2], 0.55))), n.mul(w[2], w[2], 0.3), n.mul(n.inv(wall), up, n.add(0.18, n.mul(g[3], 0.3))), n.mul(wall, g[2], 0.22))
    dirt = n.sat(n.mul(dirt, DIRT))
    chip = n.mul(n.smooth(0.62, 0.72, n.add(n.mul(w[3], 0.62), n.mul(bend, 0.5), n.mul(g[3], 0.12))), min(1, amount * 1.6), n.sat(n.add(n.mul(metal, 1.4), 0.25)))
    rust = n.mul(chip, n.smooth(0.35, 0.65, g[3]), n.sat(n.mul(metal, 1.4)), min(1, DIRT * 1.6))
    cut_ = n.mul(w[0], min(1, amount * 1.5))
    grease = n.mul(n.smooth(0.25, 0.9, n.hand), n.smooth(0.2, 0.7, w[2]), wall, amount)
    patchy = n.math("MINIMUM", n.math("MAXIMUM", n.add(n.mul(n.add(w[2], -0.28), 1.2), g[3], -0.5), -0.6), 0.6)
    tone = n.mix(n.math("MAXIMUM", n.mul(patchy, -0.16), 0.0), n.mix(n.math("MAXIMUM", n.mul(patchy, 0.16), 0.0), n.base, n.mix(1.0, n.base, n.base, "ADD")), (0, 0, 0))
    c = n.mix(n.mul(cut_, 0.3, n.add(0.4, n.mul(metal, 0.6))), tone, (0.33, 0.33, 0.32))
    c = n.mix(n.mul(chip, 0.8), c, n.mix(g[3], (0.29, 0.28, 0.268), (0.43, 0.42, 0.40)))
    c = n.mix(n.mul(rust, 0.85), c, n.mix(g[3], (0.13, 0.045, 0.016), (0.30, 0.115, 0.038)))
    c = n.mix(n.mul(dirt, 0.62), c, n.mix(g[3], (0.064, 0.0525, 0.039), (0.106, 0.0875, 0.065)))
    c = n.mix(n.mul(grease, 0.14), c, (0, 0, 0))
    r = n.lerp(n.add(n.rough, n.mul(patchy, 0.12)), 0.34, n.mul(cut_, 0.35, metal))
    r = n.lerp(r, 0.36, n.mul(chip, 0.6))
    r = n.lerp(r, 0.88, n.math("MAXIMUM", rust, n.mul(dirt, 0.85)))
    side = n.add(n.mul(n.math("LESS_THAN", r, 0.5), 1.8), -0.8)
    r = n.math("MAXIMUM", n.sat(n.add(r, n.mul(n.add(n.mul(grease, 0.24), n.mul(w[2], -0.06)), side))), 0.06)
    m = n.mul(n.lerp(n.metal, 0.9, n.mul(chip, n.math("GREATER_THAN", metal, 0.25))), n.inv(n.mul(rust, 0.85)), n.inv(n.mul(dirt, 0.6)))
    # (OldRust, for machines kept clean, is left out here: these places are old.)
    # The lean of the normal: along the two axes of the face, as the sheet lies.
    s = [n.mul(n.add(n.mul(g[k], 2.0), -1.0), 0.55 * amount) for k in (0, 1)]
    ax = n.new("ShaderNodeSeparateXYZ")
    ab = n.new("ShaderNodeVectorMath", operation="ABSOLUTE")
    n.link(n.nrm, ab.inputs[0])
    n.link(ab.outputs[0], ax.inputs[0])
    flat = n.math("GREATER_THAN", ax.outputs[2], n.math("MAXIMUM", ax.outputs[0], ax.outputs[1]))
    ew = n.mul(n.inv(flat), n.math("GREATER_THAN", ax.outputs[0], ax.outputs[1]))
    ns = n.mul(n.inv(flat), n.inv(ew))
    lean = n.new("ShaderNodeCombineXYZ")
    n.link(n.mul(s[0], n.add(flat, ns)), lean.inputs[0])
    n.link(n.add(n.mul(s[1], flat), n.mul(s[0], ew)), lean.inputs[1])
    n.link(n.mul(s[1], n.add(ew, ns)), lean.inputs[2])
    v = n.new("ShaderNodeVectorMath", operation="ADD")
    n.link(n.normal or n.nrm, v.inputs[0])
    n.link(lean.outputs[0], v.inputs[1])
    nv = n.new("ShaderNodeVectorMath", operation="NORMALIZE")
    n.link(v.outputs[0], nv.inputs[0])
    ao = n.mix(1.0, c, n.mix(n.ao, (0.45, 0.45, 0.45), (1, 1, 1)), "MULTIPLY") if not isinstance(n.ao, float) else c
    p = n.shader(ao, r, m, nv.outputs[0])
    if n.glow is not None:
        n.link(n.glow, p.inputs["Emission Color"])
        p.inputs["Emission Strength"].default_value = 1.0
    if cut:
        n.through(p.outputs[0], n.math("GREATER_THAN", n.alpha, 0.5))
    else:
        n.link(p.outputs[0], n.out.inputs[0])


def glass(mat):
    n = Surface(mat)
    w, g = n.w, n.g
    lw = n.new("ShaderNodeLayerWeight")
    lw.inputs[0].default_value = 0.5
    rim = n.math("POWER", lw.outputs["Facing"], 3.0)
    smear = n.mul(n.smooth(0.2, 0.9, n.hand), n.add(0.35, n.mul(n.smooth(0.3, 0.7, w[2]), 0.65)))
    film = n.sat(n.add(n.mul(w[2], 0.7), n.mul(g[3], 0.25), -0.14))
    dirt = n.sat(n.add(n.mul(n.add(n.mul(smear, 0.3), n.mul(w[0], 0.4)), AMOUNT * 1.6), n.mul(n.add(film, g[2]), 0.4 * DIRT * 1.6)))
    o = n.sat(n.add(n.math("MAXIMUM", n.mul(n.alpha, 0.45) if not isinstance(n.alpha, float) else n.alpha * 0.45, 0.05), n.mul(dirt, 0.55), n.mul(rim, 0.45)))
    r = n.sat(n.add(0.04, n.mul(n.add(n.mul(smear, 0.3), n.mul(w[0], 0.2)), min(1, AMOUNT * 1.3)), n.mul(film, 0.35 * min(1, DIRT * 1.3))))
    n.through(n.shader(n.mix(dirt, n.base, (0.42, 0.43, 0.39)), r, 0.0, n.normal).outputs[0], o)


def fluid(mat):
    n = Surface(mat)
    lw = n.new("ShaderNodeLayerWeight")
    lw.inputs[0].default_value = 0.5
    through = n.inv(lw.outputs["Facing"])
    cloud = n.add(n.mul(n.sheet("T_PropWear.png", 0.45)[2], 0.6), n.mul(n.w[2], 0.4))
    motes = n.smooth(0.82, 0.97, n.sheet("T_PropGrain.png", 2.0)[3])
    o = n.add(0.35, n.mul(n.mul(through, n.add(0.72, n.mul(cloud, 0.28))), 0.58))
    base = n.mix(1.0, n.base, n.mix(cloud, (0.55, 0.55, 0.55), (1, 1, 1)), "MULTIPLY")
    base = n.mix(n.mul(motes, 0.12), base, (1, 1, 1))
    p = n.shader(base, 0.06)
    if n.glow is not None:
        n.link(n.glow, p.inputs["Emission Color"])
        n.link(n.mul(n.add(0.25, n.mul(cloud, 0.75)), n.add(0.4, n.mul(through, 0.6))), p.inputs["Emission Strength"])
    n.through(p.outputs[0], o)


def plain(mat, see_through):
    n = Surface(mat, False)
    p = n.shader(n.base, n.rough, n.metal, n.normal)
    if see_through:
        n.through(p.outputs[0], n.alpha)
    else:
        n.link(p.outputs[0], n.out.inputs[0])


def lit(mat):
    """A lamp's own light (the game's M_GunGlow)."""
    n = Surface(mat, False)
    p = n.shader(n.base, 0.4)
    n.link(n.base, p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = 7.0
    n.link(p.outputs[0], n.out.inputs[0])


# Which of the game's materials a slot has when its model carries no pictures of its own (SX_ pieces on shared sheets).
SHARED = {"ST_Green": "ST_BeamRust", "ST_Plate": "ST_BeamRust", "ST_Blue": "ST_BeamBlue", "ST_Rust": "ST_BeamShip_End", "ST_Stone": "ST_BeamStone", "ST_Concrete": "ST_CeilConcrete_A",
          "ST_Tile": "ST_CeilTile_A", "ST_Hull": "ST_CeilTile_A", "ST_Tube_Glow": "ST_TubeLamp",
          "SX_Stains": "SX_EdgeDirt_A", "SX_Litter": "SX_Grit_A", "SX_OldWood": "SX_PewOld", "SX_OldLinen": "SX_BedOld", "ServerRack_0": "ServerRack", "GrowthVat_0": "GrowthVat", "GrowthVat_1": "GrowthVat"}
SLOTS = {("ServerRack", "Main"): "ServerRack_0", ("GrowthVat", "Industrial"): "GrowthVat_0", ("GrowthVat", "Glass"): "GrowthVat_1"}


def material(mat, look, model):
    """The preview's material for one slot; made once, then shared."""
    name = mat.name.split(".0")[0]
    slot = next((s for (m, part), s in SLOTS.items() if m == model and part in name), None)
    key = slot or (name if name.startswith(("SX_", "ST_")) or name in SHARED else f"{model}:{name}")
    if key in A._mats:
        return A._mats[key]
    if key in SHARED and SHARED[key] != model:
        load(SHARED[key])
        return A._mats[key]
    if name.startswith("SX_") and look != "Glass":
        plain(mat, look == "Decal")
    elif name.endswith("_Glow"):
        lit(mat)
    elif look == "Glass":
        glass(mat)
    elif look == "Fluid":
        fluid(mat)
    else:
        solid(mat, look == "Cutout")
    A._mats[key] = mat
    return mat


def load(name):
    """A model as one mesh, standing as the game has it (front to -Y)."""
    if name in _models:
        return _models[name]
    path = os.path.join(GLB, name, f"{name}.glb")
    look = looks(path)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    bpy.context.view_layer.update()
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new if o.type == "MESH" and o.name in bpy.context.view_layer.objects]
    for o in meshes:
        for s in o.material_slots:
            if s.material:
                s.material = material(s.material, look.get(s.material.name.split(".0")[0], "Solid"), name)
    out = []
    for o in meshes:
        me = o.data.copy()
        me.transform(o.matrix_world)
        for i, s in enumerate(o.material_slots):
            me.materials[i] = s.material
        out.append(me)
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    if not name.startswith(("SX_", "ST_")) or name in ("SX_RackOpen", "SX_RackGutted", "SX_VatDry"):
        # Centred on the ground, as codex_prep leaves it.
        lo = Vector([min(v.co[k] for m in out for v in m.vertices) for k in range(3)])
        hi = Vector([max(v.co[k] for m in out for v in m.vertices) for k in range(3)])
        for m in out:
            for v in m.vertices:
                v.co -= Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
    _models[name] = out
    return out


def put(name, at, yaw, scale=1.0):
    turned = round(yaw) % 360 if abs(yaw - round(yaw)) < 0.01 and round(yaw) % 90 == 0 else 0
    if turned:
        # Blender's box projection goes by a face's direction before the object is turned, and the wear lies in world
        # places: a quarter turn would smear it. So that turn is put into the mesh.
        if (name, turned) not in _models:
            _models[name, turned] = [m.copy() for m in load(name)]
            for m in _models[name, turned]:
                m.transform(Matrix.Rotation(math.radians(turned), 4, "Z"))
        for m in _models[name, turned]:
            A.place(m, at, 0.0, scale)
        return
    for m in load(name):
        A.place(m, at, yaw, scale)
