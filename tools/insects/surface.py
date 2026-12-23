"""Gives a hive insect a real shell (docs/design/insect-motion.md "Looks"). One set of rules for every model: pores and grain
from photo-scanned leather, growth rings, pale worn edges, dirt in the joints, thin amber rims, a dark back and a lighter
belly, bristles on legs and plate edges. Keeps the model's shape, UVs, skeleton, clips and material names (the game tints
`*_Chitin` with the hive's colour, so the shell stays near grey).

blender -b -P tools/insects/surface.py -- <in.glb> <out.glb> <scan folder> [size=2048] [hairs=1400] [own=0] [gain=1.6] [round=0]
Scans (CC0, ambientCG): Leather021 (grain), Leather037 (pebbles), 1K JPG, each in a folder of its name."""
import io
import math
import os
import random
import sys
import urllib.request
import zipfile

import bpy
import mathutils

ARGS = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT, SCANS = ARGS[:3]
OPT = dict(a.split("=") for a in ARGS[3:])
SRC, OUT, SCANS = map(os.path.abspath, (SRC, OUT, SCANS))
os.makedirs(os.path.dirname(OUT), exist_ok=True)
SIZE = int(OPT.get("size", 2048))
HAIRS = int(OPT.get("hairs", 1400))
OWN = float(OPT.get("own", 0))  # keep this much of the model's own colour (a real animal's photographs), this bright
ROUND = int(OPT.get("round", 0))  # 1: a coarse model gets a rounder skin, same number of triangles
OWN_GAIN = float(OPT.get("gain", 1.6))


class Nodes:
    """Short words for building a shader."""

    def __init__(self, mat):
        self.t = mat.node_tree
        self.n = self.t.nodes

    def add(self, kind, **kw):
        node = self.n.new(kind)
        for k, v in kw.items():
            if hasattr(node, k):
                setattr(node, k, v)
            else:
                node.inputs[k.replace("_", " ")].default_value = v
        return node

    def link(self, a, b):
        self.t.links.new(a, b)

    def math(self, op, a, b=0.0, clamp=False):
        m = self.n.new("ShaderNodeMath")
        m.operation = op
        m.use_clamp = clamp
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                m.inputs[i].default_value = v
            else:
                self.link(v, m.inputs[i])
        return m.outputs[0]

    def ramp(self, v, lo, hi, a=0.0, b=1.0):
        m = self.n.new("ShaderNodeMapRange")
        m.interpolation_type = "SMOOTHSTEP"
        self.link(v, m.inputs[0])
        for i, x in enumerate((lo, hi, a, b)):
            m.inputs[i + 1].default_value = x
        return m.outputs[0]

    def mix(self, f, a, b, how="MIX"):
        m = self.n.new("ShaderNodeMix")
        m.data_type = "RGBA"
        m.blend_type = how
        for s, v in ((m.inputs[0], f), (m.inputs[6], a), (m.inputs[7], b)):
            if isinstance(v, (int, float)):
                s.default_value = v
            elif isinstance(v, tuple):
                s.default_value = (*v, 1.0)
            else:
                self.link(v, s)
        return m.outputs[2]


def fetch(name):
    """Downloads a scan (CC0) the first time it is wanted."""
    folder = os.path.join(SCANS, name)
    if not os.path.isdir(folder):
        ask = urllib.request.Request(f"https://ambientcg.com/get?file={name}_1K-JPG.zip", headers={"User-Agent": "texture-fetch/1.0"})
        with urllib.request.urlopen(ask, timeout=120) as r:
            pack = zipfile.ZipFile(io.BytesIO(r.read()))
        os.makedirs(folder)
        for f in pack.namelist():
            if f.endswith(".jpg") and os.path.basename(f) == f:
                pack.extract(f, folder)
    return folder


def scan(n, name, kind, where, scale):
    folder = fetch(name)
    path = next(os.path.join(folder, f) for f in sorted(os.listdir(folder)) if f.endswith(f"_{kind}.jpg"))
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = "Non-Color"
    tex = n.add("ShaderNodeTexImage", image=img, projection="BOX", projection_blend=0.35)
    m = n.add("ShaderNodeMapping")
    m.inputs["Scale"].default_value = (scale,) * 3
    n.link(where, m.inputs[0])
    n.link(m.outputs[0], tex.inputs[0])
    return n.ramp(tex.outputs[0], 0.0, 1.0)


def shell(mat, length, soft):
    """The shell's colour, roughness and bumps, for baking. `length`: the creature's, in metres."""
    n = Nodes(mat)
    bsdf = next(x for x in n.n if x.type == "BSDF_PRINCIPLED")
    had_normal = bsdf.inputs["Normal"].links[0].from_socket if bsdf.inputs["Normal"].links else None
    had_colour = bsdf.inputs["Base Color"].links[0].from_socket if bsdf.inputs["Base Color"].links else None
    size = length / 2.4  # detail as on a 2.4 m one; a small one's is finer
    where = n.add("ShaderNodeTexCoord").outputs["Object"]
    geo = n.add("ShaderNodeNewGeometry")
    up = n.add("ShaderNodeSeparateXYZ")
    n.link(geo.outputs["Normal"], up.inputs[0])

    def noise(scale, detail=6.0, rough=0.6, distort=0.0):
        x = n.add("ShaderNodeTexNoise", Scale=scale / size, Detail=detail, Roughness=rough, Distortion=distort)
        n.link(where, x.inputs["Vector"])
        return x.outputs[0]

    ao = n.add("ShaderNodeAmbientOcclusion", samples=6)
    ao.inputs["Distance"].default_value = 0.10 * size
    hollow = n.ramp(ao.outputs["AO"], 0.25, 0.85, 1.0, 0.0)
    bevel = n.add("ShaderNodeBevel", samples=4)
    bevel.inputs["Radius"].default_value = 0.012 * size
    dot = n.add("ShaderNodeVectorMath", operation="DOT_PRODUCT")
    n.link(bevel.outputs[0], dot.inputs[0])
    n.link(geo.outputs["Normal"], dot.inputs[1])
    edge = n.math("MULTIPLY", n.ramp(dot.outputs["Value"], 0.80, 0.985, 1.0, 0.0), n.ramp(hollow, 0.1, 0.6, 1.0, 0.0))
    grain = scan(n, "Leather021", "Displacement", where, 3.2 / size)
    pebble = scan(n, "Leather037", "Displacement", where, 2.1 / size)
    broad = noise(4.0, 5.0, 0.55, 0.6)
    fine = noise(26.0, 8.0, 0.7)
    # Growth rings: lines that follow the shell round, uneven, stronger in some places.
    wave = n.add("ShaderNodeTexWave", bands_direction="Y", Scale=9.0 / size, Distortion=9.0, Detail=3.0)
    wave.inputs["Detail Scale"].default_value = 0.6
    n.link(where, wave.inputs["Vector"])
    rings = n.math("MULTIPLY", n.ramp(wave.outputs[1], 0.25, 0.8), n.ramp(broad, 0.42, 0.62))
    # Pits: sunk pores in patches, as on a beetle's back.
    vor = n.add("ShaderNodeTexVoronoi", Scale=62.0 / size)
    n.link(where, vor.inputs["Vector"])
    pits = n.math("MULTIPLY", n.ramp(vor.outputs[0], 0.12, 0.42, 1.0, 0.0), n.ramp(broad, 0.40, 0.60, 1.0, 0.1))
    # A few long hair-thin scratches from fighting: stretched cells, only here and there.
    long = n.add("ShaderNodeMapping")
    long.inputs["Scale"].default_value = (30.0 / size, 2.2 / size, 14.0 / size)
    long.inputs["Rotation"].default_value = (0.3, 0.5, 0.7)
    n.link(where, long.inputs[0])
    cuts = n.add("ShaderNodeTexVoronoi", feature="DISTANCE_TO_EDGE", Scale=1.0)
    n.link(long.outputs[0], cuts.inputs["Vector"])
    scratch = n.math("MULTIPLY", n.ramp(cuts.outputs[0], 0.004, 0.018, 1.0, 0.0), n.ramp(noise(3.1, 3.0), 0.56, 0.66))
    worn = n.math("MULTIPLY", edge, n.ramp(fine, 0.40, 0.62))
    dirt = n.math("MULTIPLY", hollow, n.ramp(fine, 0.25, 0.65, 0.55, 1.0), clamp=True)
    back = n.ramp(up.outputs[2], -0.35, 0.65)

    if soft:
        base = n.mix(n.ramp(fine, 0.3, 0.7), (0.30, 0.155, 0.075), (0.46, 0.27, 0.15))
        base = n.mix(n.math("MULTIPLY", rings, 0.6), base, (0.20, 0.09, 0.045))
        rough = n.ramp(grain, 0.2, 0.8, 0.34, 0.52)
    else:
        # Near grey: the hive's colour multiplies it. Dark and polished on top, paler and duller underneath and toward the feet.
        mottle = noise(3.2, 7.0, 0.62, 1.4)
        base = n.mix(back, (0.52, 0.43, 0.34), (0.105, 0.095, 0.09))
        base = n.mix(n.ramp(mottle, 0.40, 0.58, 0.0, 0.85), base, (0.022, 0.019, 0.019))
        base = n.mix(n.ramp(noise(8.0, 11.0, 0.72, 1.0), 0.55, 0.72, 0.0, 0.5), base, (0.60, 0.44, 0.30))
        if had_colour is not None:
            grey = n.add("ShaderNodeRGBToBW")
            n.link(had_colour, grey.inputs[0])
            if OWN > 0:
                base = n.mix(OWN, base, n.mix(1.0, had_colour, (OWN_GAIN,) * 3, "MULTIPLY"))
            else:
                base = n.mix(0.55, base, n.mix(1.0, base, n.mix(n.ramp(grey.outputs[0], 0.05, 0.6), (0.22, 0.20, 0.20), (2.1, 1.9, 1.7)), "MULTIPLY"))
        base = n.mix(n.math("MULTIPLY", rings, 0.45), base, (0.015, 0.012, 0.012))
        base = n.mix(n.math("MULTIPLY", pits, 0.6), base, (0.012, 0.01, 0.01))
        base = n.mix(n.math("MULTIPLY", scratch, 0.30), base, (0.62, 0.54, 0.44))
        base = n.mix(n.math("MULTIPLY", edge, 0.55), base, (0.85, 0.46, 0.20))
        base = n.mix(n.math("MULTIPLY", worn, 0.55), base, (1.0, 0.85, 0.66))
        rough = n.ramp(broad, 0.35, 0.65, 0.27, 0.44)
        rough = n.math("ADD", rough, n.math("MULTIPLY", n.ramp(back, 0.0, 1.0, 1.0, 0.0), 0.12))
        rough = n.math("ADD", rough, n.math("MULTIPLY", pits, 0.30))
        rough = n.math("ADD", rough, n.math("MULTIPLY", n.math("ADD", worn, scratch), 0.18))
        rough = n.math("ADD", rough, n.math("MULTIPLY", grain, 0.10))
        # Cave dust lies in patches on what faces up, thickest where nothing rubs it off.
        dust = n.math("MULTIPLY", n.ramp(up.outputs[2], 0.15, 0.85), n.ramp(noise(5.5, 9.0, 0.68, 0.8), 0.44, 0.66, 0.06, 0.62))
        dust = n.math("MULTIPLY", dust, n.ramp(edge, 0.1, 0.6, 1.0, 0.25))
        base = n.mix(dust, base, (0.40, 0.33, 0.25))
        rough = n.math("ADD", rough, n.math("MULTIPLY", dust, 0.55))
    base = n.mix(n.math("MULTIPLY", dirt, 0.6), base, (0.05, 0.036, 0.026))
    rough = n.math("ADD", rough, n.math("MULTIPLY", dirt, 0.34), clamp=True)

    height = n.math("MULTIPLY", grain, 0.55)
    height = n.math("ADD", height, n.math("MULTIPLY", pebble, 0.30))
    height = n.math("ADD", height, n.math("MULTIPLY", rings, -0.55))
    height = n.math("ADD", height, n.math("MULTIPLY", pits, -0.9))
    height = n.math("ADD", height, n.math("MULTIPLY", broad, 0.45))
    height = n.math("ADD", height, n.math("MULTIPLY", fine, 0.30))
    height = n.math("ADD", height, n.math("MULTIPLY", scratch, -0.18))
    bump = n.add("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.85
    bump.inputs["Distance"].default_value = 0.0042 * size
    n.link(height, bump.inputs["Height"])
    if had_normal is not None:
        n.link(had_normal, bump.inputs["Normal"])
    n.link(base, bsdf.inputs["Base Color"])
    n.link(rough, bsdf.inputs["Roughness"])
    n.link(bump.outputs[0], bsdf.inputs["Normal"])
    for name, v in (("Metallic", 0.0), ("Alpha", 1.0)):
        for l in list(bsdf.inputs[name].links):
            n.t.links.remove(l)
        bsdf.inputs[name].default_value = v
    # The occlusion goes to its own sheet through an unlit copy.
    return {"base": base, "rough": rough, "ao": ao.outputs["AO"], "bsdf": bsdf}


def reshape(mesh, mats, rounder):
    """Even sheets and, for a coarse model, a rounder shape: welds the skin, rounds it,
    then lays the shell out afresh so that every part gets the same share of the sheet and nothing is smeared."""
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    had = sum(len(p.vertices) - 2 for p in mesh.data.polygons)
    if rounder:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.remove_doubles(threshold=1e-5)
        bpy.ops.object.mode_set(mode="OBJECT")
        if mesh.data.has_custom_normals:
            bpy.ops.mesh.customdata_custom_splitnormals_clear()
        sub = mesh.modifiers.new("round", "SUBSURF")
        sub.levels = 1
        sub.boundary_smooth = "PRESERVE_CORNERS"
        while mesh.modifiers[0] != sub:
            bpy.ops.object.modifier_move_up(modifier=sub.name)
        bpy.ops.object.modifier_apply(modifier=sub.name)
        thin = mesh.modifiers.new("thin", "DECIMATE")  # and back to the count it had: triangles go where the curves are
        thin.ratio = min(1.0, had / sum(len(p.vertices) - 2 for p in mesh.data.polygons))
        while mesh.modifiers[0] != thin:
            bpy.ops.object.modifier_move_up(modifier=thin.name)
        bpy.ops.object.modifier_apply(modifier=thin.name)
        for p in mesh.data.polygons:
            p.use_smooth = True
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(55))
    old = mesh.data.uv_layers.active
    old.active_render = True
    old_name = old.name
    new = mesh.data.uv_layers.new(name="shell", do_init=True)
    mesh.data.uv_layers.active = new
    for slot, m in enumerate(mesh.data.materials):
        if m not in mats:
            continue
        for p in mesh.data.polygons:
            p.select = p.material_index == slot
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(62), island_margin=0.0025, correct_aspect=False)
        bpy.ops.object.mode_set(mode="OBJECT")
    return old_name


def bake(mesh, mats):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.samples = int(OPT.get("samples", 1))
    s.cycles.use_denoising = False
    s.render.bake.margin = 6
    s.render.bake.use_selected_to_active = False
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    sheets = {}
    others = [m for m in mesh.data.materials if m not in mats]
    spare = {}
    for m in others:  # kept as they are: they bake into a throwaway picture
        node = m.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.new("spare", 16, 16)
        m.node_tree.nodes.active = node
        spare[m] = node
    for what in ("base", "orm", "normal"):
        undo = []
        for m, made in mats.items():
            t = m.node_tree
            img = bpy.data.images.new(f"{m.name}_{what}", SIZE, SIZE, alpha=False)
            img.colorspace_settings.name = "sRGB" if what == "base" else "Non-Color"
            node = t.nodes.new("ShaderNodeTexImage")
            node.image = img
            t.nodes.active = node
            sheets[(m, what)] = img
            if what != "normal":
                out = next(x for x in t.nodes if x.type == "OUTPUT_MATERIAL" and x.is_active_output)
                emit = t.nodes.new("ShaderNodeEmission")
                if what == "base":
                    t.links.new(made["base"], emit.inputs[0])
                else:
                    c = t.nodes.new("ShaderNodeCombineColor")
                    t.links.new(made["ao"], c.inputs[0])
                    t.links.new(made["rough"], c.inputs[1])
                    c.inputs[2].default_value = 0.0
                    t.links.new(c.outputs[0], emit.inputs[0])
                t.links.new(emit.outputs[0], out.inputs[0])
                undo.append((t, made["bsdf"], out))
        bpy.ops.object.bake(type="NORMAL" if what == "normal" else "EMIT", use_clear=True)
        for t, bsdf, out in undo:
            t.links.new(bsdf.outputs[0], out.inputs[0])
    for m, node in spare.items():
        m.node_tree.nodes.remove(node)
    return sheets


def finish(m, base, orm, normal):
    """The plain material the game gets: three sheets."""
    t = m.node_tree
    t.nodes.clear()
    out = t.nodes.new("ShaderNodeOutputMaterial")
    b = t.nodes.new("ShaderNodeBsdfPrincipled")
    t.links.new(b.outputs[0], out.inputs[0])
    pic = {}
    for k, i in (("base", base), ("orm", orm), ("normal", normal)):
        i.pack()
        pic[k] = t.nodes.new("ShaderNodeTexImage")
        pic[k].image = i
    t.links.new(pic["base"].outputs[0], b.inputs["Base Color"])
    sep = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(pic["orm"].outputs[0], sep.inputs[0])
    t.links.new(sep.outputs[1], b.inputs["Roughness"])
    t.links.new(sep.outputs[2], b.inputs["Metallic"])
    nm = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(pic["normal"].outputs[0], nm.inputs["Color"])
    t.links.new(nm.outputs[0], b.inputs["Normal"])
    m.use_backface_culling = False


def bristles(mesh, count, length):
    """Stiff hairs, thin three-sided spikes: on legs most, some on the plates' lower edges. Skinned like the skin they grow from."""
    me = mesh.data
    size = length / 2.4
    rng = random.Random(7)
    legs = [g.index for g in mesh.vertex_groups if any(k in g.name.lower() for k in ("femur", "tibia", "tarsus", "coxa", "leg", "arm", "patella", "palp", "tip", "chelic"))]
    leg = set(legs)
    faces, weights = [], []
    for p in me.polygons:
        v = me.vertices[p.vertices[0]]
        top = max(v.groups, key=lambda g: g.weight, default=None)
        w = p.area * (5.0 if top is not None and top.group in leg else (0.9 if p.normal.z < 0.1 else 0.22))
        faces.append(p)
        weights.append(w)
    pick = rng.choices(faces, weights, k=count)
    vs, fs, skin, uvs = [], [], [], []
    uv = me.uv_layers.active.data
    slots = []
    for p in pick:
        k = rng.randrange(1, len(p.vertices) - 1) if len(p.vertices) > 3 else 1
        ids = (0, k, k + 1)
        a, b = sorted((rng.random(), rng.random()))
        bary = (a, b - a, 1 - b)
        at = sum((me.vertices[p.vertices[i]].co * w for i, w in zip(ids, bary)), mathutils.Vector())
        nrm = p.normal
        lean = (nrm + mathutils.Vector((rng.uniform(-.5, .5), rng.uniform(-.1, .8), rng.uniform(-.7, .1)))).normalized()
        long = size * rng.choice((0.018, 0.024, 0.03, 0.042)) * rng.uniform(0.7, 1.25)
        wide = size * 0.0013 + long * 0.028
        side = lean.cross(nrm if abs(lean.dot(nrm)) < 0.98 else mathutils.Vector((1, 0, 0))).normalized()
        other = lean.cross(side)
        start = len(vs)
        mid = at + lean * long * 0.55 + mathutils.Vector((0, 0, -long * 0.05))
        tip = at + lean * long + mathutils.Vector((0, 0, -long * 0.2))
        for c, r in ((at - lean * wide, wide), (mid, wide * 0.6)):
            for j in range(3):
                ang = j * 2.0944
                vs.append(c + (side * math.cos(ang) + other * math.sin(ang)) * r)
        vs.append(tip)
        for j in range(3):
            q = (j + 1) % 3
            fs += [(start + j, start + q, start + 3 + q, start + 3 + j), (start + 3 + j, start + 3 + q, start + 6)]
            slots += [p.material_index] * 2
        spot = uv[p.loop_indices[ids[0]]].uv.copy()
        groups = {}
        for i, w in zip(ids, bary):
            for g in me.vertices[p.vertices[i]].groups:
                groups[g.group] = groups.get(g.group, 0.0) + g.weight * w
        skin += [groups] * 7
        uvs += [spot] * 7
    hm = bpy.data.meshes.new("bristles")
    hm.from_pydata(vs, [], fs)
    for m in me.materials:
        hm.materials.append(m)
    layer = hm.uv_layers.new(name=me.uv_layers.active.name)
    for poly, slot in zip(hm.polygons, slots):
        poly.material_index = slot
        poly.use_smooth = True
        for li in poly.loop_indices:
            layer.data[li].uv = uvs[hm.loops[li].vertex_index]
    o = bpy.data.objects.new("bristles", hm)
    bpy.context.scene.collection.objects.link(o)
    o.matrix_world = mesh.matrix_world.copy()
    names = {g.index: g.name for g in mesh.vertex_groups}
    for g in mesh.vertex_groups:
        o.vertex_groups.new(name=g.name)
    for i, groups in enumerate(skin):
        for g, w in groups.items():
            o.vertex_groups[names[g]].add([i], w, "REPLACE")
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.join()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=SRC)
    for o in [o for o in bpy.data.objects if o.name.startswith("Icosphere")]:
        bpy.data.objects.remove(o)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    arm.data.pose_position = "REST"
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    bpy.context.view_layer.update()
    for mesh in meshes:
        dims = max((mesh.matrix_world.to_scale().x * d for d in mesh.dimensions))
        length = max(dims, 0.3) if len(meshes) == 1 else max(max(m.dimensions) for m in meshes)
        mats = {}
        for m in mesh.data.materials:
            if m is not None and m not in mats and ("Chitin" in m.name or "Soft" in m.name):
                mats[m] = shell(m, min(length, 2.6), "Soft" in m.name)
        if not mats:
            continue
        old = reshape(mesh, mats, ROUND)
        sheets = bake(mesh, mats)
        mesh.data.uv_layers.remove(mesh.data.uv_layers[old])
        mesh.data.uv_layers.active.active_render = True
        for m in mats:
            finish(m, sheets[(m, "base")], sheets[(m, "orm")], sheets[(m, "normal")])
        if HAIRS and mesh is max(meshes, key=lambda x: len(x.data.polygons)):
            bristles(mesh, HAIRS, min(length, 2.6))
    arm.data.pose_position = "POSE"
    bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", export_animation_mode="ACTIONS", export_image_format="JPEG",
                              export_jpeg_quality=88, export_yup=True, export_apply=False)
    print("SURFACE", os.path.basename(OUT), os.path.getsize(OUT) // 1024, "KB", sum(len(p.vertices) - 2 for m in bpy.data.objects if m.type == "MESH" for p in m.data.polygons), "tris")


main()
