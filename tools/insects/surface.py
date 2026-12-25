"""Gives a hive insect a real shell (docs/design/insect-motion.md "Looks"). One set of rules for every model: pores and grain
from photo-scanned leather, growth rings, pale worn edges, dirt in the joints, thin amber rims, a dark back and a lighter
belly, bristles on legs and plate edges. Keeps the model's shape, UVs, skeleton, clips and material names (the game tints
`*_Chitin` with the hive's colour, so the shell stays near grey).

blender -b -P tools/insects/surface.py -- <in.glb> <out.glb> <scan folder> [size=2048] [hairs=1400] [own=0] [gain=1.6] [round=0] [flesh=0] [look=plain]
Scans (CC0, ambientCG): Leather021 (grain), Leather037 (pebbles), Rust004 (blotches and pitting), 1K JPG, each in a folder of its name."""
import io
import math
import os
import random
import sys
import urllib.request
import zipfile

import bpy
import mathutils
import numpy as np
from mathutils.bvhtree import BVHTree

ARGS = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT, SCANS = ARGS[:3]
OPT = dict(a.split("=") for a in ARGS[3:])
SRC, OUT, SCANS = map(os.path.abspath, (SRC, OUT, SCANS))
os.makedirs(os.path.dirname(OUT), exist_ok=True)
SIZE = int(OPT.get("size", 2048))
HAIRS = int(OPT.get("hairs", 1400))
OWN = float(OPT.get("own", 0))  # keep this much of the model's own colour (a real animal's photographs), this bright
ROUND = int(OPT.get("round", 0))  # 1: a coarse model gets a rounder skin, same number of triangles
FLESH = int(OPT.get("flesh", 0))  # 1: fills hollow plates and open tube ends with flesh
OWN_GAIN = float(OPT.get("gain", 1.6))
# Each kind wears its own shell. back, belly: colours; band: stripes across body and legs (colour, how many to 2.4 m, how strong); mottle: big dark
# patches; stain, grain: how much of the scans' own speckle shows; cuts: scratches; pits: sunk pores; ridge: fine lines along the plates; veins:
# branching lines under the shell; gloss: taken off the roughness; dust: cave dust on what faces up;
# own: how much of the raw model's painted speckle shows; band's last: where along the body the bands begin in full (fainter before it).
LOOKS = {
    "plain": dict(rust=1.0, own=0.55, worn=0.55, edge=0.55, back=(0.105, 0.095, 0.09), belly=(0.52, 0.43, 0.34), mottle=0.85, stain=0.8, grain=0.55, cuts=0.30, pits=0.6, dust=1.0),
    # The queen: old, dark and polished as a chestnut, red where light comes through, fine lines along every plate.
    "queen": dict(back=(0.060, 0.026, 0.024), belly=(0.34, 0.155, 0.095), mottle=0.45, stain=0.16, grain=0.14, cuts=0.12, pits=0.15, dust=0.22, ridge=0.8, veins=0.55, gloss=0.12),
    # The ravager: iron black, scarred, its plates' edges rubbed pale.
    "ravager": dict(back=(0.060, 0.062, 0.070), belly=(0.30, 0.25, 0.21), mottle=0.35, stain=0.10, grain=0.10, cuts=0.35, pits=0.18, dust=0.35, ridge=0.45, gloss=0.07, own=0.04, worn=0.06, edge=0.12),
    # The warrior: a sand-coloured digger with dark bands, thick with pores.
    "warrior": dict(back=(0.185, 0.098, 0.044), belly=(0.36, 0.235, 0.135), mottle=0.18, stain=0.08, grain=0.10, cuts=0.15, pits=0.45, dust=0.45, own=0.04, worn=0.08, edge=0.20, band=((0.050, 0.030, 0.022), 5.5, 0.85, 0.10)),
    # The razorwing: a wasp. Smooth black with burnt orange bands.
    "razorwing": dict(back=(0.022, 0.020, 0.024), belly=(0.070, 0.052, 0.045), mottle=0.0, stain=0.10, grain=0.08, cuts=0.10, pits=0.20, dust=0.10, band=((0.36, 0.125, 0.028), 13.0, 0.90, 0.05), gloss=0.10),
    # The wyrm: pale, dull, caked with the earth it goes through.
    "wyrm": dict(back=(0.21, 0.150, 0.115), belly=(0.60, 0.46, 0.36), mottle=0.25, stain=0.45, grain=0.35, cuts=0.55, pits=0.3, dust=1.5, ridge=0.35, gloss=-0.10),
}
LOOK = {**dict(rust=0.12, own=0.10, worn=0.30, edge=0.35, ridge=0.0, veins=0.0, gloss=0.0, band=None), **LOOKS[OPT.get("look", "plain")]}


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


def scan(n, name, kind, where, scale, colour=False):
    folder = fetch(name)
    path = next(os.path.join(folder, f) for f in sorted(os.listdir(folder)) if f.endswith(f"_{kind}.jpg"))
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    tex = n.add("ShaderNodeTexImage", image=img, projection="BOX", projection_blend=0.35)
    m = n.add("ShaderNodeMapping")
    m.inputs["Scale"].default_value = (scale,) * 3
    n.link(where, m.inputs[0])
    n.link(m.outputs[0], tex.inputs[0])
    return tex.outputs[0] if colour else n.ramp(tex.outputs[0], 0.0, 1.0)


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
    blotch = scan(n, "Rust004", "Color", where, 1.9 / size, True)
    pitting = scan(n, "Rust004", "Displacement", where, 1.9 / size)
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

    if mat.name.endswith("_Wing") and LOOK is not LOOKS["plain"]:  # a dry skin between dark veins, clouded towards the tip
        base = n.mix(n.ramp(broad, 0.35, 0.65), (0.20, 0.115, 0.050), (0.33, 0.215, 0.11))
        net = n.add("ShaderNodeTexVoronoi", feature="DISTANCE_TO_EDGE", Scale=13.0 / size)
        n.link(where, net.inputs["Vector"])
        rib = n.ramp(net.outputs[0], 0.015, 0.055, 1.0, 0.0)
        base = n.mix(rib, base, (0.030, 0.018, 0.014))
        base = n.mix(n.math("MULTIPLY", n.ramp(fine, 0.4, 0.7), 0.35), base, (0.07, 0.042, 0.028))
        rough = n.ramp(grain, 0.2, 0.8, 0.22, 0.40)
    elif soft:
        base = n.mix(n.ramp(fine, 0.3, 0.7), (0.13, 0.070, 0.045), (0.24, 0.135, 0.085))
        base = n.mix(n.math("MULTIPLY", rings, 0.6), base, (0.075, 0.035, 0.022))
        rough = n.ramp(grain, 0.2, 0.8, 0.34, 0.52)
    else:
        # Near grey: the hive's colour multiplies it. Dark and polished on top, paler and duller underneath and toward the feet.
        smooth = OPT.get("look", "plain") != "plain"  # broad soft clouds; the plain look keeps the old fine speckle
        mottle = noise(3.2, *((3.0, 0.45) if smooth else (7.0, 0.62)), 1.4)
        base = n.mix(back, LOOK["belly"], LOOK["back"])
        base = n.mix(n.ramp(mottle, 0.40, 0.58, 0.0, LOOK["mottle"]), base, (0.022, 0.019, 0.019))
        base = n.mix(n.ramp(noise(8.0, *((4.0, 0.5) if smooth else (11.0, 0.72)), 1.0), 0.55, 0.72, 0.0, 0.6 * LOOK["mottle"]), base, (0.60, 0.44, 0.30))
        if LOOK["band"]:
            colour, many, strong, start = LOOK["band"]
            sep = n.add("ShaderNodeSeparateXYZ")
            n.link(where, sep.inputs[0])
            run = n.math("ADD", n.math("MULTIPLY", sep.outputs[1], many / 2.4 / size), n.math("MULTIPLY", noise(2.2, 4.0, 0.6), 0.55))
            run = n.math("ADD", run, n.math("MULTIPLY", sep.outputs[2], 0.45 * many / 2.4 / size))  # aslant, so hanging legs are banded too
            saw = n.math("ABSOLUTE", n.math("SUBTRACT", n.math("FRACT", run), 0.5))
            begin = n.ramp(sep.outputs[1], start * size, (start + 0.12) * size, 0.22, 1.0)
            stripe = n.ramp(n.math("ADD", saw, n.math("MULTIPLY", n.math("SUBTRACT", fine, 0.5), 0.10)), 0.27, 0.33)
            base = n.mix(n.math("MULTIPLY", n.math("MULTIPLY", stripe, begin), strong), base, colour)
        if LOOK["veins"]:
            thread = n.math("ABSOLUTE", n.math("SUBTRACT", noise(5.0, 4.0, 0.5, 1.2), 0.5))
            thread = n.math("MAXIMUM", n.ramp(thread, 0.0, 0.022, 1.0, 0.0),
                            n.math("MULTIPLY", n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", noise(13.0, 3.0, 0.5, 0.8), 0.5)), 0.0, 0.03, 1.0, 0.0), 0.6))
            base = n.mix(n.math("MULTIPLY", thread, LOOK["veins"]), base, (0.42, 0.085, 0.040))
        if had_colour is not None:
            grey = n.add("ShaderNodeRGBToBW")
            n.link(had_colour, grey.inputs[0])
            if OWN > 0:
                base = n.mix(OWN, base, n.mix(1.0, had_colour, (OWN_GAIN,) * 3, "MULTIPLY"))
            else:
                base = n.mix(LOOK["own"], base, n.mix(1.0, base, n.mix(n.ramp(grey.outputs[0], 0.05, 0.6), (0.22, 0.20, 0.20), (2.1, 1.9, 1.7)), "MULTIPLY"))
        if OWN == 0:  # a photographed surface's own blotches, pits and stains, not drawn ones
            stain = n.add("ShaderNodeHueSaturation", Saturation=0.45, Value=5.2)
            n.link(blotch, stain.inputs["Color"])
            base = n.mix(LOOK["stain"], base, n.mix(1.0, base, stain.outputs[0], "MULTIPLY"))
            base = n.mix(LOOK["grain"], base, n.mix(1.0, base, n.mix(n.ramp(grain, 0.3, 0.75), (0.45, 0.42, 0.40), (1.9, 1.8, 1.7)), "MULTIPLY"))
        base = n.mix(n.math("MULTIPLY", rings, 0.45), base, (0.015, 0.012, 0.012))
        base = n.mix(n.math("MULTIPLY", pits, LOOK["pits"]), base, (0.012, 0.01, 0.01))
        base = n.mix(n.math("MULTIPLY", scratch, LOOK["cuts"]), base, (0.62, 0.54, 0.44))
        base = n.mix(n.math("MULTIPLY", edge, LOOK["edge"]), base, (0.85, 0.46, 0.20))
        base = n.mix(n.math("MULTIPLY", worn, LOOK["worn"]), base, (1.0, 0.85, 0.66))
        rough = n.ramp(broad, 0.35, 0.65, 0.27, 0.44)
        rough = n.math("ADD", rough, n.math("MULTIPLY", n.ramp(back, 0.0, 1.0, 1.0, 0.0), 0.12))
        rough = n.math("ADD", rough, n.math("MULTIPLY", pits, 0.30))
        rough = n.math("ADD", rough, n.math("MULTIPLY", n.math("ADD", worn, scratch), 0.18))
        rough = n.math("ADD", rough, n.math("MULTIPLY", grain, 0.10))
        rough = n.math("SUBTRACT", rough, LOOK["gloss"])
        # Cave dust lies in patches on what faces up, thickest where nothing rubs it off.
        dust = n.math("MULTIPLY", n.ramp(up.outputs[2], 0.15, 0.85), n.ramp(noise(5.5, *((3.5, 0.5) if smooth else (9.0, 0.68)), 0.8), 0.44, 0.66, 0.06, 0.62))
        dust = n.math("MULTIPLY", dust, LOOK["dust"], clamp=True)
        dust = n.math("MULTIPLY", dust, n.ramp(edge, 0.1, 0.6, 1.0, 0.25))
        base = n.mix(dust, base, (0.21, 0.165, 0.12) if smooth else (0.40, 0.33, 0.25))
        rough = n.math("ADD", rough, n.math("MULTIPLY", dust, 0.55))
    base = n.mix(n.math("MULTIPLY", dirt, 0.6), base, (0.05, 0.036, 0.026))
    rough = n.math("ADD", rough, n.math("MULTIPLY", dirt, 0.34), clamp=True)

    # Bumps finer than the sheet's own dots turn into a speckle over the whole shell: broad ones here, the game's close-up grain
    # (docs/design/micro-surfaces.md) does the rest.
    calm = OPT.get("look", "plain") != "plain"
    height = n.math("MULTIPLY", grain, 0.22 if calm else 0.55)
    height = n.math("ADD", height, n.math("MULTIPLY", pebble, 0.16 if calm else 0.30))
    height = n.math("ADD", height, n.math("MULTIPLY", pitting, 0.7 * LOOK["rust"]))
    height = n.math("ADD", height, n.math("MULTIPLY", rings, -0.55))
    height = n.math("ADD", height, n.math("MULTIPLY", pits, -0.9))
    height = n.math("ADD", height, n.math("MULTIPLY", broad, 0.45))
    height = n.math("ADD", height, n.math("MULTIPLY", noise(20.0, 2.0, 0.5) if calm else fine, 0.22 if calm else 0.30))
    height = n.math("ADD", height, n.math("MULTIPLY", scratch, -0.18))
    if not soft and LOOK["ridge"]:
        comb = n.add("ShaderNodeMapping")
        comb.inputs["Scale"].default_value = (70.0 / size, 5.0 / size, 40.0 / size)
        n.link(where, comb.inputs[0])
        lines = n.add("ShaderNodeTexNoise", Scale=1.0, Detail=3.0, Roughness=0.5, Distortion=0.4)
        n.link(comb.outputs[0], lines.inputs["Vector"])
        height = n.math("ADD", height, n.math("MULTIPLY", lines.outputs[0], 1.6 * LOOK["ridge"]))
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


def brood(mat, eggs=0.055):
    """The queen's sac (tools/insects/queen.py): wet skin stretched thin over eggs. Pale where it is tightest, amber and creased at
    the folds, veins over the sides, the eggs a shade darker through it. The model's first UVs say how near a fold we are."""
    n = Nodes(mat)
    bsdf = next(x for x in n.n if x.type == "BSDF_PRINCIPLED")
    tex = n.add("ShaderNodeTexCoord")
    where = tex.outputs["Object"]
    uv = n.add("ShaderNodeSeparateXYZ")
    n.link(tex.outputs["UV"], uv.inputs[0])
    fold, high = uv.outputs[0], uv.outputs[1]  # 1 in a fold, 1 on top of the back

    def noise(scale, detail=6.0, rough=0.6, distort=0.0):
        x = n.add("ShaderNodeTexNoise", Scale=scale, Detail=detail, Roughness=rough, Distortion=distort)
        n.link(where, x.inputs["Vector"])
        return x.outputs[0]

    def cells(scale, wobble, feature):
        """Cells with a wavering outline, for veins and eggs."""
        push = n.add("ShaderNodeTexNoise", Scale=scale * 1.7, Detail=3.0)
        n.link(where, push.inputs["Vector"])
        part = n.add("ShaderNodeVectorMath", operation="SCALE")
        n.link(push.outputs["Color"], part.inputs[0])
        part.inputs["Scale"].default_value = wobble
        at = n.add("ShaderNodeVectorMath", operation="ADD")
        n.link(where, at.inputs[0])
        n.link(part.outputs[0], at.inputs[1])
        v = n.add("ShaderNodeTexVoronoi", feature=feature, Scale=scale)
        n.link(at.outputs[0], v.inputs["Vector"])
        return v.outputs["Distance"]

    ao = n.add("ShaderNodeAmbientOcclusion", samples=6)
    ao.inputs["Distance"].default_value = 0.22
    hollow = n.ramp(ao.outputs["AO"], 0.25, 0.9, 1.0, 0.0)
    grain = scan(n, "Leather021", "Displacement", where, 2.6)
    pebble = scan(n, "Leather037", "Displacement", where, 1.7)
    broad, middle, fine = noise(0.9, 5.0, 0.55, 0.5), noise(4.5, 7.0, 0.62, 0.8), noise(34.0, 8.0, 0.7)
    side = n.ramp(high, 0.2, 0.75, 1.0, 0.15)
    big = n.math("MULTIPLY", n.ramp(cells(1.9, 0.30, "DISTANCE_TO_EDGE"), 0.010, 0.050, 1.0, 0.0), n.ramp(broad, 0.36, 0.52))
    small = n.math("MULTIPLY", n.ramp(cells(6.5, 0.11, "DISTANCE_TO_EDGE"), 0.012, 0.075, 1.0, 0.0), n.ramp(middle, 0.40, 0.56))
    vein = n.math("MULTIPLY", n.math("MAXIMUM", big, n.math("MULTIPLY", small, 0.6)), side)
    egg = n.ramp(cells(1.0 / (2 * eggs), 0.02, "F1"), 0.16, 0.44, 1.0, 0.0)
    egg = n.math("MULTIPLY", n.math("MULTIPLY", egg, n.ramp(middle, 0.34, 0.56)), n.ramp(fold, 0.35, 0.85, 1.0, 0.0))
    # Fine creases run along the body, away from each fold.
    crease = n.add("ShaderNodeMapping")
    crease.inputs["Scale"].default_value = (26.0, 2.4, 26.0)
    n.link(where, crease.inputs[0])
    lines = n.add("ShaderNodeTexNoise", Scale=1.0, Detail=5.0, Roughness=0.65)
    n.link(crease.outputs[0], lines.inputs["Vector"])
    creases = n.math("MULTIPLY", n.ramp(lines.outputs[0], 0.40, 0.62), n.ramp(fold, 0.25, 0.95, 0.12, 1.0))

    base = n.mix(n.ramp(broad, 0.32, 0.68), (0.52, 0.27, 0.13), (0.70, 0.47, 0.29))
    base = n.mix(n.ramp(middle, 0.42, 0.66, 0.0, 0.5), base, (0.46, 0.17, 0.085))
    base = n.mix(n.math("MULTIPLY", egg, 0.70), base, (0.30, 0.115, 0.032))
    base = n.mix(n.ramp(fold, 0.45, 1.0, 0.0, 0.78), base, (0.205, 0.070, 0.028))
    base = n.mix(n.math("MULTIPLY", creases, 0.34), base, (0.20, 0.085, 0.036))
    base = n.mix(n.math("MULTIPLY", vein, 0.85), base, (0.13, 0.022, 0.024))
    base = n.mix(n.ramp(fine, 0.56, 0.80, 0.0, 0.10), base, (0.80, 0.62, 0.44))
    base = n.mix(n.ramp(n.math("ADD", pebble, n.math("MULTIPLY", middle, 0.6)), 0.60, 1.15, 0.0, 0.16), base, (0.30, 0.12, 0.05))
    # Where it drags, soil sticks to the wet skin.
    up = n.add("ShaderNodeSeparateXYZ")
    n.link(where, up.inputs[0])
    low = n.math("MULTIPLY", n.ramp(n.math("ADD", up.outputs[2], n.math("MULTIPLY", middle, 0.5)), 0.28, 0.72, 1.0, 0.0), n.ramp(fine, 0.36, 0.58, 0.25, 1.0))
    base = n.mix(n.math("MULTIPLY", low, 0.75), base, (0.075, 0.048, 0.030))
    base = n.mix(n.math("MULTIPLY", hollow, 0.55), base, (0.07, 0.030, 0.016))
    rough = n.ramp(middle, 0.35, 0.65, 0.14, 0.30)
    rough = n.math("ADD", rough, n.math("MULTIPLY", creases, 0.12))
    rough = n.math("ADD", rough, n.math("MULTIPLY", low, 0.40))
    rough = n.math("ADD", rough, n.math("MULTIPLY", fine, 0.06), clamp=True)
    height = n.math("ADD", n.math("MULTIPLY", grain, 0.16), n.math("MULTIPLY", pebble, 0.10))
    height = n.math("ADD", height, n.math("MULTIPLY", creases, -1.5))
    height = n.math("ADD", height, n.math("MULTIPLY", vein, 0.9))
    height = n.math("ADD", height, n.math("MULTIPLY", egg, 2.0))
    height = n.math("ADD", height, n.math("MULTIPLY", low, 0.8))
    bump = n.add("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.9
    bump.inputs["Distance"].default_value = 0.0075
    n.link(height, bump.inputs["Height"])
    n.link(base, bsdf.inputs["Base Color"])
    n.link(rough, bsdf.inputs["Roughness"])
    n.link(bump.outputs[0], bsdf.inputs["Normal"])
    bsdf.inputs["Metallic"].default_value = 0.0
    return {"base": base, "rough": rough, "ao": ao.outputs["AO"], "bsdf": bsdf}


def flesh(mesh, cells=46):
    """Fills what is hollow: under a plate and in the open end of a limb one saw nothing but a black hole. For every bone's own
    skin, the space that skin closes in on most sides becomes a lump of soft flesh just under it. It moves with that one
    bone, so nothing stretches."""
    soft = next((i for i, m in enumerate(mesh.data.materials) if m is not None and "Soft" in m.name), None)
    if soft is None:
        return
    sac = any(m is not None and m.name.endswith("_Brood") for m in mesh.data.materials)  # the queen's is a closed skin
    me = mesh.data
    me.calc_loop_triangles()
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    owner = np.array([max(v.groups, key=lambda g: g.weight).group if v.groups else -1 for v in me.vertices])
    tris = np.array([t.vertices[:] for t in me.loop_triangles])
    ways = [(x, y, z) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1) if (x, y, z) != (0, 0, 0)]
    made = []
    for bone in np.unique(owner):
        name = mesh.vertex_groups[int(bone)].name if bone >= 0 else ""
        mine = tris[(owner[tris] == bone).all(1)]
        if len(mine) < 40 or any(k in name for k in ("Wing", "Elytron", "Antenna")) or (sac and "Abdomen" in name):
            continue
        a, b, c = (co[mine[:, i]] for i in range(3))
        lo, hi = np.minimum(np.minimum(a, b), c).min(0), np.maximum(np.maximum(a, b), c).max(0)
        step = float((hi - lo).max()) / cells
        dims = np.ceil((hi - lo) / step).astype(int) + 5
        skin = np.zeros(dims, bool)
        fine = int(np.ceil(np.sqrt(max(((b - a) ** 2).sum(1).max(), ((c - a) ** 2).sum(1).max())) / step * 1.5)) + 1
        for i in range(fine + 1):
            for j in range(fine + 1 - i):
                p = a + (b - a) * (i / fine) + (c - a) * (j / fine)
                at = ((p - lo) / step).astype(int) + 2
                skin[at[:, 0], at[:, 1], at[:, 2]] = True
        shut = np.zeros(dims, np.int8)
        for way in ways:  # which cells see the skin this way
            back = tuple(slice(max(0, -w), n - max(0, w)) for w, n in zip(way, dims))
            ahead = tuple(slice(max(0, w), n - max(0, -w)) for w, n in zip(way, dims))
            seen = skin.copy()
            for _ in range(int(dims.max())):
                seen[back] |= seen[ahead].copy()
            shut += seen
        inside = (shut >= 15) & ~skin
        for axis in range(3):  # a cell clear of the skin
            inside &= ~np.roll(skin, 1, axis) & ~np.roll(skin, -1, axis)
        if inside.sum() < 30:
            continue
        ids, vs, fs = {}, [], []
        corner = {0: ((0, 0, 0), (0, 1, 0), (0, 1, 1), (0, 0, 1)), 1: ((0, 0, 0), (0, 0, 1), (1, 0, 1), (1, 0, 0)), 2: ((0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0))}
        for axis in range(3):
            for way in (1, -1):
                for cell in np.argwhere(inside & ~np.roll(inside, -way, axis)):
                    quad = []
                    for k in corner[axis]:
                        q = list(cell + k)
                        q[axis] = cell[axis] + (1 if way > 0 else 0)
                        q = tuple(int(x) for x in q)
                        if q not in ids:
                            ids[q] = len(vs)
                            vs.append(tuple(lo + (np.array(q) - 2) * step))
                        quad.append(ids[q])
                    fs.append(quad if way > 0 else quad[::-1])
        lump = bpy.data.meshes.new("flesh")
        lump.from_pydata(vs, [], fs)
        for m in me.materials:
            lump.materials.append(m)
        lump.uv_layers.new(name=me.uv_layers.active.name)
        o = bpy.data.objects.new("flesh", lump)
        bpy.context.scene.collection.objects.link(o)
        o.matrix_world = mesh.matrix_world.copy()
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        ease = o.modifiers.new("ease", "SMOOTH")
        ease.factor, ease.iterations = 0.5, 7
        bpy.ops.object.modifier_apply(modifier=ease.name)
        thin = o.modifiers.new("thin", "DECIMATE")
        thin.ratio = min(1.0, 350 / max(1, 2 * len(fs)))
        bpy.ops.object.modifier_apply(modifier=thin.name)
        for p in o.data.polygons:
            p.material_index = soft
            p.use_smooth = True
        o.vertex_groups.new(name=name).add(range(len(o.data.vertices)), 1.0, "REPLACE")
        made.append(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in made + [mesh]:
        o.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    if made:
        bpy.ops.object.join()
    print("SURFACE flesh in", len(made), "parts")


def unwrap(mesh, slot):
    """Cuts the skin into few, large, smooth-edged pieces: every face goes to the one of six sides that the skin round it
    faces, crumbs join the piece they touch, and each piece is laid flat from its side."""
    me = mesh.data
    uv = me.uv_layers.active.data
    mine = [p.index for p in me.polygons if p.material_index == slot]
    place = {f: i for i, f in enumerate(mine)}
    by_edge = {}
    for f in mine:
        for e in me.polygons[f].edge_keys:
            by_edge.setdefault(e, []).append(place[f])
    pairs = np.array([(fs[0], g) for fs in by_edge.values() for g in fs[1:]], int).reshape(-1, 2)
    own = np.array([me.polygons[f].normal[:] for f in mine])
    area = np.array([me.polygons[f].area for f in mine])[:, None]
    round_it = own * area
    for _ in range(8):
        total = round_it.copy()
        np.add.at(total, pairs[:, 0], round_it[pairs[:, 1]])
        np.add.at(total, pairs[:, 1], round_it[pairs[:, 0]])
        round_it = total / np.maximum(np.linalg.norm(total, axis=1, keepdims=True), 1e-12) * area
    sides = np.array([(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)], float)
    like = round_it / np.maximum(np.linalg.norm(round_it, axis=1, keepdims=True), 1e-12) @ sides.T
    face = own @ sides.T
    like = np.where(face > 0.25, like, like - 3)  # never from behind or edge on
    label = like.argmax(1)
    near = [[] for _ in mine]
    for i, j in pairs:
        near[i].append(j)
        near[j].append(i)
    for _ in range(6):
        piece = np.full(len(mine), -1)
        lists = []
        for i in range(len(mine)):
            if piece[i] >= 0:
                continue
            piece[i] = len(lists)
            group = [i]
            for k in group:
                for j in near[k]:
                    if piece[j] < 0 and label[j] == label[i]:
                        piece[j] = piece[i]
                        group.append(j)
            lists.append(group)
        moved = 0
        for group in sorted(lists, key=len):
            if len(group) > 24:
                break
            votes = {}
            for k in group:
                for j in near[k]:
                    if piece[j] != piece[k]:
                        votes[label[j]] = votes.get(label[j], 0) + 1
            for side in sorted(votes, key=votes.get, reverse=True):
                if (face[group, side] > 0.2).all():
                    label[group] = side
                    moved += 1
                    break
        if not moved:
            break
    flat = {0: (1, 2, 1), 1: (1, 2, -1), 2: (0, 2, -1), 3: (0, 2, 1), 4: (0, 1, 1), 5: (0, 1, -1)}
    for i, f in enumerate(mine):
        x, y, way = flat[int(label[i])]
        for li in me.polygons[f].loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            uv[li].uv = (co[x] * way + 7.0 * float(label[i]), co[y] + 0.0)
    return len(lists)


def islands(me, slot):
    """The sheet's pieces: faces of `slot` that share a corner on it."""
    uv = me.uv_layers.active.data
    parent = {}

    def top(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    first = {}
    for p in me.polygons:
        if p.material_index != slot:
            continue
        parent[p.index] = p.index
        for li in p.loop_indices:
            key = (me.loops[li].vertex_index, round(uv[li].uv.x, 5), round(uv[li].uv.y, 5))
            if key in first:
                parent[top(p.index)] = top(first[key])
            else:
                first[key] = p.index
    out = {}
    for i in parent:
        out.setdefault(top(i), []).append(i)
    return out.values()


def lay_out(mesh, slot, tree):
    """Fills the sheet: a part nobody sees (shut in by other skin) gets a third of the room, the rest shares what is left."""
    me = mesh.data
    layer = me.uv_layers.active.data
    ways = [mathutils.Vector(w).normalized() for w in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1), (1, 1, 1), (-1, 1, 1), (1, -1, 1), (-1, -1, 1), (1, 1, -1), (-1, 1, -1), (1, -1, -1), (-1, -1, -1))]
    for island in islands(me, slot):
        seen = 0
        look = island[:: max(1, len(island) // 6)]
        for f in look:
            p = me.polygons[f]
            out = [w for w in ways if w.dot(p.normal) > 0.2]
            seen += sum(1 for w in out if tree.ray_cast(p.center + p.normal * 0.004, w, 3.0)[0] is None) > 0
        if seen == 0:
            for f in island:
                for li in me.polygons[f].loop_indices:
                    layer[li].uv *= 0.33
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_mode(type="FACE")
    bpy.ops.mesh.select_all(action="DESELECT")
    mesh.active_material_index = slot
    bpy.ops.object.material_slot_select()  # this sheet's own faces only (uv.select_all would take the whole mesh)
    bpy.context.scene.tool_settings.use_uv_select_sync = True
    bpy.ops.uv.pack_islands(rotate=True, scale=True, margin_method="FRACTION", margin=0.0007, shape_method="CONVEX")
    bpy.ops.object.mode_set(mode="OBJECT")


def rounder(mesh):
    """Welds a coarse model's skin and rounds it, with as many triangles as it had."""
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    had = sum(len(p.vertices) - 2 for p in mesh.data.polygons)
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


def reshape(mesh, mats):
    """Even sheets: lays the shell out afresh so that every part gets the same share of the sheet and nothing is smeared."""
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    if FLESH:
        flesh(mesh)
    old = mesh.data.uv_layers.active
    old.active_render = True
    old_name = old.name
    new = mesh.data.uv_layers.new(name="shell", do_init=True)
    mesh.data.uv_layers.active = new
    tree = BVHTree.FromPolygons([v.co for v in mesh.data.vertices], [tuple(p.vertices) for p in mesh.data.polygons])
    for slot, m in enumerate(mesh.data.materials):
        if m not in mats:
            continue
        unwrap(mesh, slot)
        lay_out(mesh, slot, tree)
    return old_name


def bake(mesh, mats):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.samples = int(OPT.get("samples", 1))
    s.cycles.use_denoising = False
    s.render.bake.margin = 4
    s.render.bake.use_selected_to_active = False
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    sheets = {}
    for mine in mats:  # one material at a time: two big sheets at once take more memory than most machines have
        spare = {}
        for m in mesh.data.materials:  # the rest bake into a throwaway picture
            if m is not mine:
                node = m.node_tree.nodes.new("ShaderNodeTexImage")
                node.image = bpy.data.images.new("spare", 16, 16)
                m.node_tree.nodes.active = node
                spare[m] = node
        made, t = mats[mine], mine.node_tree
        room = SIZE if mine.name.endswith(("_Chitin", "_Brood")) else SIZE // 2  # flesh and wings need less
        for what in ("base", "orm", "normal"):
            img = bpy.data.images.new(f"{mine.name}_{what}", room, room, alpha=False)
            img.colorspace_settings.name = "sRGB" if what == "base" else "Non-Color"
            node = t.nodes.new("ShaderNodeTexImage")
            node.image = img
            t.nodes.active = node
            sheets[(mine, what)] = img
            out = next(x for x in t.nodes if x.type == "OUTPUT_MATERIAL" and x.is_active_output)
            if what != "normal":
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
            s.cycles.samples = int(OPT.get("samples", (3 if room > 2048 else 6) if what == "normal" and LOOK is not LOOKS["plain"] and "look" in OPT else 1))
            bpy.ops.object.bake(type="NORMAL" if what == "normal" else "EMIT", use_clear=True)
            img.pack()
            t.links.new(made["bsdf"].outputs[0], out.inputs[0])
            print("SURFACE baked", mine.name, what, flush=True)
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
    bare = {i for i, m in enumerate(me.materials) if m is not None and m.name.endswith("_Brood")}
    for p in me.polygons:
        if p.material_index in bare:
            continue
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
    sacs = [m for m in meshes if any(x is not None and x.name.endswith("_Brood") for x in m.data.materials)]
    for mesh in meshes:
        if ROUND and mesh not in sacs:  # the queen's sac is round from the start
            rounder(mesh)
    if sacs and len(meshes) > 1:
        body = next(m for m in meshes if m not in sacs)
        bpy.ops.object.select_all(action="DESELECT")
        for m in sacs + [body]:
            m.select_set(True)
        bpy.context.view_layer.objects.active = body
        bpy.ops.object.join()
        for i, m in enumerate(body.data.materials):  # the import made a second copy of a material both parts have
            first = next(k for k, other in enumerate(body.data.materials) if other.name.split(".")[0] == m.name.split(".")[0])
            if first != i:
                for p in body.data.polygons:
                    if p.material_index == i:
                        p.material_index = first
        used = {p.material_index for p in body.data.polygons}
        for i in sorted(set(range(len(body.data.materials))) - used, reverse=True):
            body.data.materials.pop(index=i)
        for m in body.data.materials:
            m.name = m.name.split(".")[0]
        meshes = [body]
    for mesh in meshes:
        dims = max((mesh.matrix_world.to_scale().x * d for d in mesh.dimensions))
        length = max(dims, 0.3) if len(meshes) == 1 else max(max(m.dimensions) for m in meshes)
        mats = {}
        for m in mesh.data.materials:
            if m is not None and m not in mats and m.name.endswith("_Brood"):
                mats[m] = brood(m)
            elif m is not None and m not in mats and ("Chitin" in m.name or "Soft" in m.name):
                mats[m] = shell(m, min(length, 2.6), "Soft" in m.name)
        if not mats:
            continue
        old = reshape(mesh, mats)
        print("SURFACE laid out", flush=True)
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
