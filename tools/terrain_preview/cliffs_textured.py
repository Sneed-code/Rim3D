"""Textured eye-level preview of the natural cliffs (docs/design/natural-cliffs.md) in Blender Cycles, from what the sim
lays down: the rock's drawn surface, the scanned cliffs, their ledge plants and the map's own plants.

  simrun ... --dress-json map.json
  blender -b --python tools/terrain_preview/cliffs_textured.py -- map.json OUT.jpg --assets DIR --cam X,Y,H --look X,Y,H
          [--torches X,Y,H;X,Y,H] [--old-kit DIR] [--clearing M] [--bare] [--lens MM] [--size WxH] [--samples N] [--exposure E] [--sun ELEVATION,AZIMUTH] [--rock granite|limestone|sandstone|basalt]

Cam and look are in map metres; H over the ground (cam) or over the water table (look, or "cam" with @ in front).
DIR holds kit/<scan>.blend (one mesh each), tex/<scan>/{BaseColor,Normal,Roughness[,Opacity]}.jpg, plants/<id>.blend,
ph/<model>/<model>.gltf (Poly Haven) and ph/<sky>.hdr. What stands in for game assets here is only a stand-in.
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
import mathutils
import numpy as np

ARGV = sys.argv[sys.argv.index("--") + 1:]


def arg(name, default=None):
    return ARGV[ARGV.index(name) + 1] if name in ARGV else default


D = arg("--assets")
SCANS = {k: v["scan"] for k, v in json.load(open(os.path.join(os.path.dirname(__file__), "../../data/defs/Rules/CliffScans.json")))[0]["scans"].items()}
ORIGIN = {k: v["originM"] for k, v in json.load(open(os.path.join(os.path.dirname(__file__), "../../data/defs/Rules/CliffScans.json")))[0]["scans"].items()}
# The one rock a map is of: the colour its scans are pulled towards (linear), and how far.
ROCKS = {"granite": ((0.27, 0.245, 0.205), 0.8), "limestone": ((0.40, 0.37, 0.31), 0.95), "sandstone": ((0.33, 0.22, 0.14), 0.5), "basalt": ((0.105, 0.098, 0.09), 0.75)}
FERNS = [("wdvlditia", 9), ("seEoW", 6), ("tkytbjdia", 5), ("sjli7", 6), ("siroZ", 6)]
SHRUBS = [("ud4geejja", 7), ("shqke", 6), ("ulrtcjsia", 5), ("sjli7", 6), ("ukgkcilia", 4), ("tjejafeia", 3), ("wdvlditia", 9)]
GRASSES = [("vczndjqja", 8), ("wiljearqx", 8)]
TREES = ["island_tree_01", "island_tree_02", "island_tree_03", "tree_small_02", "jacaranda_tree"]


def img(path, colour):
    im = bpy.data.images.load(path, check_existing=True)
    im.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return im


class Nodes:
    """Short hand for building a material."""

    def __init__(self, name):
        self.mat = bpy.data.materials.new(name)
        self.nt = self.mat.node_tree
        self.bsdf = self.nt.nodes["Principled BSDF"]

    def new(self, kind, **props):
        n = self.nt.nodes.new(kind)
        for k, v in props.items():
            setattr(n, k, v)
        return n

    def link(self, a, b):
        if isinstance(a, (int, float)):
            b.default_value = a
        elif isinstance(a, tuple):
            b.default_value = (*a, 1.0) if len(a) == 3 else a
        else:
            self.nt.links.new(a, b)

    def math(self, op, a, b=0.0, c=0.0):
        n = self.new("ShaderNodeMath", operation=op)
        for k, v in enumerate((a, b, c)):
            self.link(v, n.inputs[k])
        return n.outputs[0]

    def mix(self, fac, a, b, blend="MIX"):
        n = self.new("ShaderNodeMix", data_type="RGBA", blend_type=blend)
        self.link(fac, n.inputs["Factor"])
        self.link(a, n.inputs["A"])
        self.link(b, n.inputs["B"])
        return n.outputs["Result"]

    def ramp(self, v, lo, hi, a=0.0, b=1.0):
        n = self.new("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP")
        self.link(v, n.inputs["Value"])
        for k, x in (("From Min", lo), ("From Max", hi), ("To Min", a), ("To Max", b)):
            n.inputs[k].default_value = x
        return n.outputs["Result"]

    def noise(self, scale, detail=4.0, vec=None):
        n = self.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        self.link(vec or self.new("ShaderNodeNewGeometry").outputs["Position"], n.inputs["Vector"])
        return n.outputs["Fac"]

    def attr(self, name, kind="GEOMETRY"):
        return self.new("ShaderNodeAttribute", attribute_name=name, attribute_type=kind).outputs["Fac"]

    def tex(self, path, colour, vec, box=False):
        n = self.new("ShaderNodeTexImage", image=img(path, colour))
        if box:
            n.projection = "BOX"
            n.projection_blend = 0.3
        if vec is not None:
            self.link(vec, n.inputs["Vector"])
        return n.outputs["Color"]

    def scaled(self, metres):
        m = self.new("ShaderNodeMapping")
        m.inputs["Scale"].default_value = (1 / metres,) * 3
        self.link(self.new("ShaderNodeNewGeometry").outputs["Position"], m.inputs["Vector"])
        return m.outputs["Vector"]


def average(tid):
    im = img(f"{D}/tex/{tid}/BaseColor.jpg", True)
    px = np.empty(len(im.pixels), "f")
    im.pixels.foreach_get(px)
    c = px.reshape(-1, 4)[::97, :3]
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    c = c[c.sum(1) > 0.02]
    return c.mean(0)


def rock_finish(n, col, rough, table, rock, avg):
    """The shared look of all rock on the map: pulled towards its colour, stained, mossy on top, wet by the water."""
    target, pull = ROCKS[rock]
    gain = tuple(float(np.clip(1 + pull * (t / max(a, 0.01) - 1), 0.35, 3.5)) for t, a in zip(target, avg))
    col = n.mix(1.0, col, gain, "MULTIPLY")
    # Scans of other places keep their light and dark but only part of their own hue.
    grey = n.new("ShaderNodeRGBToBW")
    n.link(col, grey.inputs[0])
    own = n.new("ShaderNodeCombineColor")
    low = 0.2126 * target[0] + 0.7152 * target[1] + 0.0722 * target[2]
    for k in range(3):
        n.link(n.math("MULTIPLY", grey.outputs[0], target[k] / low), own.inputs[k])
    col = n.mix(0.85 * pull, col, own.outputs[0])
    # Rust runs out of the cracks here and there.
    col = n.mix(n.math("MULTIPLY", n.ramp(n.noise(0.11, 4), 0.5, 0.66), 0.55), col, n.mix(1.0, col, (1.25, 0.84, 0.5), "MULTIPLY"))
    geo = n.new("ShaderNodeNewGeometry")
    sep = n.new("ShaderNodeSeparateXYZ")
    n.link(geo.outputs["Position"], sep.inputs[0])
    z = sep.outputs["Z"]
    # Broad light and dark, and water streaks running down the face.
    col = n.mix(1.0, col, n.mix(n.noise(0.06, 3), (0.72, 0.70, 0.68), (1.22, 1.2, 1.16)), "MULTIPLY")
    m = n.new("ShaderNodeMapping")
    m.inputs["Scale"].default_value = (0.9, 0.9, 0.05)
    n.link(geo.outputs["Position"], m.inputs["Vector"])
    streak = n.ramp(n.noise(1.0, 5, m.outputs["Vector"]), 0.54, 0.68)
    col = n.mix(n.math("MULTIPLY", streak, 0.75), col, n.mix(1.0, col, (0.30, 0.30, 0.30), "MULTIPLY"))
    # Moss and lichen where the rock faces up, broken by noise.
    up = n.new("ShaderNodeSeparateXYZ")
    n.link(geo.outputs["Normal"], up.inputs[0])
    lift = n.math("ADD", up.outputs["Z"], n.math("MULTIPLY", n.math("SUBTRACT", n.noise(0.9, 6), 0.5), 0.9))
    salt = n.ramp(z, table + 2.5, table + 8.0)
    moss = n.math("MULTIPLY", n.ramp(lift, 0.35, 0.85), salt)
    green = n.mix(n.noise(2.5, 5), (0.035, 0.050, 0.012), (0.085, 0.095, 0.028))
    col = n.mix(n.math("MULTIPLY", moss, 0.72), col, green)
    # The tide's dark band.
    edge = n.math("ADD", z, n.math("MULTIPLY", n.math("SUBTRACT", n.noise(0.5, 4), 0.5), 1.6))
    wet = n.ramp(edge, table + 0.9, table + 2.3, 1.0, 0.0)
    col = n.mix(wet, col, n.mix(1.0, col, (0.24, 0.23, 0.20), "MULTIPLY"))
    rough = n.math("SUBTRACT", rough, n.math("MULTIPLY", wet, 0.45))
    return col, n.math("MAXIMUM", rough, 0.22)


def scan_material(scan, table, rock):
    n = Nodes(scan)
    col = n.tex(f"{D}/tex/{scan}/BaseColor.jpg", True, None)
    col, rough = rock_finish(n, col, n.tex(f"{D}/tex/{scan}/Roughness.jpg", False, None), table, rock, average(scan))
    nm = n.new("ShaderNodeNormalMap")
    n.link(n.tex(f"{D}/tex/{scan}/Normal.jpg", False, None), nm.inputs["Color"])
    n.link(nm.outputs["Normal"], n.bsdf.inputs["Normal"])
    n.link(col, n.bsdf.inputs["Base Color"])
    n.link(rough, n.bsdf.inputs["Roughness"])
    return n.mat


def leaf_material(pid):
    n = Nodes(pid)
    col = n.tex(f"{D}/tex/{pid}/BaseColor.jpg", True, None)
    col = n.mix(1.0, col, n.mix(n.new("ShaderNodeObjectInfo").outputs["Random"], (1.6, 1.9, 1.3), (2.5, 2.6, 1.7)), "MULTIPLY")
    n.link(col, n.bsdf.inputs["Base Color"])
    n.bsdf.inputs["Roughness"].default_value = 0.6
    n.bsdf.inputs["Specular IOR Level"].default_value = 0.25
    red = n.new("ShaderNodeSeparateColor")  # the cut-out is in the red channel alone
    n.link(n.tex(f"{D}/tex/{pid}/Opacity.jpg", False, None), red.inputs[0])
    alpha = n.math("GREATER_THAN", red.outputs[0], 0.4)
    # Light comes through the leaf.
    glow = n.new("ShaderNodeBsdfTranslucent")
    n.link(n.mix(1.0, col, (1.0, 1.15, 0.45), "MULTIPLY"), glow.inputs["Color"])
    mixs = n.new("ShaderNodeMixShader")
    mixs.inputs[0].default_value = 0.42
    n.link(n.bsdf.outputs[0], mixs.inputs[1])
    n.link(glow.outputs[0], mixs.inputs[2])
    hole = n.new("ShaderNodeMixShader")
    n.link(alpha, hole.inputs[0])
    n.link(n.new("ShaderNodeBsdfTransparent").outputs[0], hole.inputs[1])
    n.link(mixs.outputs[0], hole.inputs[2])
    n.link(hole.outputs[0], n.nt.nodes["Material Output"].inputs["Surface"])
    return n.mat


def library(path, names):
    with bpy.data.libraries.load(path) as (src, dst):
        dst.meshes = names
    return dst.meshes


def place(me, loc, rot, scale):
    ob = bpy.data.objects.new(me.name, me)
    ob.matrix_world = mathutils.Matrix.LocRotScale(loc, rot, scale)
    bpy.context.scene.collection.objects.link(ob)
    return ob


GROUND = [("jungle", "wdjkeed", 2.2), ("leaf", "tjckaf3g", 2.0), ("grass", "vktfeilaw", 2.0), ("sand", "uinladeo", 2.4), ("coral", "tgzleibcw", 2.0),
          ("pebble", "tcplbcrs", 1.6), ("rock", "xccibbi", 4.6)]


def ground(d, cells, skin, rock):
    h, w = cells.shape[:2]
    z = np.empty((h + 1, w + 1), "f")
    z[:h, :w] = cells[..., 0]
    z[h, :w] = z[h - 1, :w]
    z[:, w] = z[:, w - 1]
    solid = ~np.isnan(skin)
    z = np.where(solid, skin, z)
    ys, xs = np.mgrid[0:h + 1, 0:w + 1]
    # The open land and the rock's drawn surface are two sheets, as in the game: they meet at a natural wall's foot, and
    # stand apart where a wall is sheer (waterfalls, tunnel mouths).
    low = np.empty((h + 1, w + 1), "f")
    low[:h, :w] = cells[..., 0]
    low[h, :w], low[:, w] = low[h - 1, :w], low[:, w - 1]
    co = np.concatenate([np.stack([xs + d["x"], ys + d["y"], v], -1).reshape(-1, 3) for v in (low, z)]).astype("f")
    hollow = np.zeros((h, w), bool)
    for x, y in d.get("hollow", []):
        hollow[y - d["y"], x - d["x"]] = True
    mass = hollow | (cells[..., 2] == 3)
    me = bpy.data.meshes.new("ground")
    nq = w * h + int(hollow.sum())
    me.vertices.add(len(co))
    me.vertices.foreach_set("co", co.ravel())
    a = ys[:h, :w] * (w + 1) + xs[:h, :w]
    a = np.concatenate([(a + mass * ((w + 1) * (h + 1))).ravel(), a[hollow]])
    me.loops.add(nq * 4)
    me.loops.foreach_set("vertex_index", np.stack([a, a + 1, a + w + 2, a + w + 1], -1).ravel().astype("i"))
    me.polygons.add(nq)
    me.polygons.foreach_set("loop_start", np.arange(0, nq * 4, 4, dtype="i"))
    me.update(calc_edges=True)
    me.polygons.foreach_set("use_smooth", np.ones(nq, bool))
    # Layer weights per corner, from the terrain, the sim's cover and the slope.
    t = cells[..., 2].astype(int)
    cov = cells[..., 3:9] / 255.0
    layer = {k: np.zeros((h, w), "f") for k, _, _ in GROUND}
    soil = np.isin(t, (2, 8, 9))
    layer["grass"][soil] = 0.95 + 0.45 * cov[..., 4][soil]
    layer["jungle"][soil] = 0.2 + cov[..., 3][soil] + 0.5 * cov[..., 2][soil]
    layer["pebble"] += np.where(soil, 0.9 * cov[..., 1], 0)
    layer["sand"][t == 1] = 1
    layer["coral"][np.isin(t, (0, 7))] = 1
    layer["pebble"][t == 4] = 1
    layer["rock"][t == 4] = 0.5
    layer["rock"][t == 3] = 1

    def corner(a):
        p = np.pad(a, 1, mode="edge")
        for _ in range(2):
            p = (p + np.roll(p, 1, 0) + np.roll(p, -1, 0) + np.roll(p, 1, 1) + np.roll(p, -1, 1)) / 5
        return (p[:-1, :-1] + p[1:, :-1] + p[:-1, 1:] + p[1:, 1:]) / 4

    w8 = {k: corner(v) for k, v in layer.items()}
    gy, gx = np.gradient(z)
    slope = np.hypot(gx, gy)
    steep = np.clip((slope - 0.55) / 0.5, 0, 1)
    # Rock that isn't steep carries soil and leaf litter; steep ground of any kind is rock.
    wild = np.where(solid, 1 - steep, 0)
    w8["jungle"] = np.maximum(w8["jungle"] * (1 - steep), 0.8 * wild)
    w8["leaf"] = 0.7 * wild
    w8["pebble"] = np.maximum(w8["pebble"], np.where(solid, np.clip(1 - np.abs(slope - 0.7) * 3, 0, 1) * 0.6, 0))
    w8["rock"] = np.where(solid, steep, np.maximum(w8["rock"] * 0.5, steep * 0.8))
    for k, v in w8.items():
        me.attributes.new("w_" + k, "FLOAT", "POINT").data.foreach_set("value", np.tile(v.astype("f").ravel(), 2))
    n = Nodes("ground")
    table = d["table"]
    col = rough = nor = weight = None
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]
    for k, tid, metres in GROUND:
        vec = n.scaled(metres)
        c, r, m = (n.tex(f"{D}/tex/{tid}/{x}.jpg", x == "BaseColor", vec, True) for x in ("BaseColor", "Roughness", "Normal"))
        # A second, turned and larger sampling hides the repeat.
        far = n.new("ShaderNodeMapping")
        far.inputs["Scale"].default_value = (1 / (metres * 3.7),) * 3
        far.inputs["Rotation"].default_value = (0, 0, 0.9)
        n.link(pos, far.inputs["Vector"])
        c = n.mix(n.ramp(n.noise(0.17, 3), 0.42, 0.6, 0.0, 0.65), c, n.tex(f"{D}/tex/{tid}/BaseColor.jpg", True, far.outputs["Vector"], True))
        if k == "rock":
            c, r = rock_finish(n, c, r, table, rock, average(tid))
        fac = n.math("MULTIPLY", n.attr("w_" + k), n.math("ADD", 0.35, n.math("MULTIPLY", n.noise(0.7 + 0.13 * len(k), 6), 1.3)))
        fac = n.math("POWER", n.math("MAXIMUM", fac, 0.0001), 3.0)
        if col is None:
            col, rough, nor, weight = c, r, m, fac
            continue
        weight = n.math("ADD", weight, fac)
        share = n.math("DIVIDE", fac, weight)
        col, rough, nor = n.mix(share, col, c), n.mix(share, rough, r), n.mix(share, nor, m)
    col = n.mix(1.0, col, n.mix(n.noise(0.025, 4), (0.78, 0.8, 0.74), (1.15, 1.12, 1.05)), "MULTIPLY")
    sep = n.new("ShaderNodeSeparateXYZ")
    n.link(pos, sep.inputs[0])
    wet = n.ramp(sep.outputs["Z"], table + 0.10, table + 0.38, 1.0, 0.0)
    col = n.mix(wet, col, n.mix(1.0, col, (0.5, 0.48, 0.45), "MULTIPLY"))
    n.link(col, n.bsdf.inputs["Base Color"])
    n.link(n.math("MAXIMUM", n.math("SUBTRACT", rough, n.math("MULTIPLY", wet, 0.5)), 0.15), n.bsdf.inputs["Roughness"])
    nm = n.new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = 0.9
    n.link(nor, nm.inputs["Color"])
    n.link(nm.outputs["Normal"], n.bsdf.inputs["Normal"])
    me.materials.append(n.mat)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("ground", me))
    sheer(d, low, z, mass, hollow, n.mat)
    return z


def sheer(d, low, z, mass, hollow, mat):
    """The plain faces behind the scans where rock stands sheer, set back into it, and tunnels' ceilings and floors' edges."""
    co = []
    h, w = mass.shape
    for y, x in np.argwhere(mass):
        for dx, dy, ax, ay, bx, by in ((-1, 0, 0, 0, 0, 1), (1, 0, 1, 0, 1, 1), (0, -1, 0, 0, 1, 0), (0, 1, 0, 1, 1, 1)):
            u, v = x + dx, y + dy
            if not (0 <= u < w and 0 <= v < h):
                continue
            la, lb, ta, tb = (float(f[y + q, x + p]) for f in (low, z) for p, q in ((ax, ay), (bx, by)))
            if not mass[v, u]:
                bottom, back = (4.0, 0.0) if hollow[y, x] else (0.0, 0.85)
                if ta < la + 1 and tb < lb + 1:
                    continue
            elif hollow[v, u] and not hollow[y, x]:
                ta, tb, bottom, back = la + 4, lb + 4, 0.0, 0.35
            else:
                continue
            a = (d["x"] + x + ax - dx * back, d["y"] + y + ay - dy * back)
            b = (d["x"] + x + bx - dx * back, d["y"] + y + by - dy * back)
            co += [(*a, la + bottom), (*b, lb + bottom), (*b, tb), (*a, ta)]
            if back:  # the strips between the face and the cell's edge
                for ea, eb in ((la, lb), (ta, tb)):
                    co += [(*a, ea), (*b, eb), (d["x"] + x + bx, d["y"] + y + by, eb), (d["x"] + x + ax, d["y"] + y + ay, ea)]
        if hollow[y, x]:
            co += [(d["x"] + x + p, d["y"] + y + q, float(low[y + q, x + p]) + 4) for p, q in ((0, 0), (0, 1), (1, 1), (1, 0))]
    if not co:
        return
    me = bpy.data.meshes.new("sheer")
    me.from_pydata(co, [], [(k, k + 1, k + 2, k + 3) for k in range(0, len(co), 4)])
    me.attributes.new("w_rock", "FLOAT", "POINT").data.foreach_set("value", np.ones(len(co), "f"))
    me.materials.append(mat)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("sheer", me))


def falls(d):
    """The falling sheets, on the same curve as UWaterfallSubsystem draws them."""
    for x, y, nx, ny, top, bottom, width in d.get("falls", []):
        drop = max(1.0, top - bottom)
        time = math.sqrt(2 * drop / 9.81)
        for layer, spread in enumerate((1.0, 1.25)):
            rows, cols = 40, 12
            co, uv = [], []
            for r in range(rows + 1):
                s = r / rows
                out = 0.12 + 0.08 * layer + 1.3 * time * s
                for c in range(cols + 1):
                    u = c / cols - 0.5
                    side = u * width * spread * (1 + 0.35 * s)
                    ripple = 0.05 * math.sin(9 * side + 5 * layer)
                    co.append((x + nx * (out + ripple) - ny * side, y + ny * (out + ripple) + nx * side, top - 4.905 * (time * s) ** 2))
                    uv.append((side, drop * s, abs(u) * 2, s))
            me = bpy.data.meshes.new("fall")
            me.from_pydata(co, [], [(r * (cols + 1) + c, r * (cols + 1) + c + 1, (r + 1) * (cols + 1) + c + 1, (r + 1) * (cols + 1) + c)
                                    for r in range(rows) for c in range(cols)])
            me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
            for k, name in enumerate(("fall_x", "fall_down", "fall_edge", "fall_s")):
                me.attributes.new(name, "FLOAT", "POINT").data.foreach_set("value", np.array([v[k] for v in uv], "f"))
            n = Nodes("fall")
            vec = n.new("ShaderNodeCombineXYZ")
            n.link(n.math("MULTIPLY", n.attr("fall_x"), 5.0), vec.inputs[0])
            n.link(n.math("MULTIPLY", n.attr("fall_down"), 0.35), vec.inputs[1])
            n.link(3.7 * layer, vec.inputs[2])
            streak = n.noise(1.0, 8, vec.outputs[0])
            thin = n.math("ADD", 0.36 + 0.12 * layer, n.math("MULTIPLY", n.math("POWER", n.attr("fall_edge"), 3.0), 0.28))
            alpha = n.math("MULTIPLY", n.ramp(n.math("SUBTRACT", streak, thin), -0.04, 0.16), 0.93)
            n.link((0.80, 0.86, 0.88), n.bsdf.inputs["Base Color"])
            n.link(0.35, n.bsdf.inputs["Roughness"])
            n.link(alpha, n.bsdf.inputs["Alpha"])
            me.materials.append(n.mat)
            bpy.context.scene.collection.objects.link(bpy.data.objects.new("fall", me))


def old_kit(folder, wanted):
    """The rock kit the scans replaced, for pictures of how it was: only the pieces asked for."""
    models = {}
    for file in ("Cliff_Kit", "Cliff_Edges", "Waterfall_Rocks"):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=f"{folder}/{file}.glb")
        for ob in [o for o in bpy.data.objects if o not in before]:
            if ob.type == "MESH" and ob.name in wanted:
                models[ob.name] = ob.data
                ob.data.use_fake_user = True
            bpy.data.objects.remove(ob)
        bpy.ops.outliner.orphans_purge(do_recursive=True)
    for image in bpy.data.images:
        if image.size[0] > 2048:
            image.scale(2048, 2048)
    return models


def sea(d, cells):
    table = d["table"]
    x0, y0, w, h = d["x"], d["y"], d["w"], d["h"]
    far = 6000
    # A bed beyond the map, so the far sea is as dark as the near one.
    me = bpy.data.meshes.new("sea")
    me.from_pydata([(x0 - far, y0 - far, table), (x0 + w + far, y0 - far, table), (x0 + w + far, y0 + h + far, table), (x0 - far, y0 + h + far, table)],
                   [], [(0, 1, 2, 3)])
    n = Nodes("sea")
    b = n.bsdf
    b.inputs["Roughness"].default_value = 0.04
    b.inputs["IOR"].default_value = 1.33
    b.inputs["Transmission Weight"].default_value = 1.0
    # Seen through more water, the bed goes from clear over turquoise to deep blue: by the bed's depth along the ray.
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]
    m = n.new("ShaderNodeMapping")
    m.inputs["Location"].default_value = (-x0 / w, -y0 / h, 0)
    m.inputs["Scale"].default_value = (1 / w, 1 / h, 1)
    n.link(pos, m.inputs["Vector"])
    im = bpy.data.images.new("depth", w, h, float_buffer=True, is_data=True)
    depth = np.clip(table - cells[..., 0], 0, 8) / 8
    # Off the map: the depth at its edge goes on.
    px = np.ones((h, w, 4), "f")
    px[..., :3] = depth[..., None]
    im.pixels.foreach_set(px.ravel())
    t = n.new("ShaderNodeTexImage", image=im, extension="EXTEND", interpolation="Cubic")
    n.link(m.outputs["Vector"], t.inputs["Vector"])
    deep = n.math("MULTIPLY", t.outputs["Color"], 8.0)
    clear = n.math("POWER", 2.718, n.math("MULTIPLY", deep, -1.15))
    tone = n.mix(n.ramp(deep, 0.4, 5.0), (0.05, 0.30, 0.27), (0.006, 0.060, 0.085))
    glass = n.new("ShaderNodeBsdfRefraction")
    glass.inputs["IOR"].default_value = 1.33
    glass.inputs["Roughness"].default_value = 0.02
    gloss = n.new("ShaderNodeBsdfGlossy")
    gloss.inputs["Roughness"].default_value = 0.08
    body = n.new("ShaderNodeBsdfDiffuse")
    n.link(tone, body.inputs["Color"])
    # Foam along the edge.
    foam = n.new("ShaderNodeBsdfDiffuse")
    foam.inputs["Color"].default_value = (0.82, 0.86, 0.86, 1)
    lace = n.math("MULTIPLY", n.ramp(deep, 0.02, 0.5, 1.0, 0.0), n.ramp(n.noise(1.4, 9), 0.52, 0.62))
    under = n.new("ShaderNodeMixShader")
    n.link(clear, under.inputs[0])
    n.link(body.outputs[0], under.inputs[1])
    n.link(glass.outputs[0], under.inputs[2])
    fres = n.new("ShaderNodeFresnel")
    fres.inputs["IOR"].default_value = 1.33
    top = n.new("ShaderNodeMixShader")
    n.link(fres.outputs[0], top.inputs[0])
    n.link(under.outputs[0], top.inputs[1])
    n.link(gloss.outputs[0], top.inputs[2])
    last = n.new("ShaderNodeMixShader")
    n.link(lace, last.inputs[0])
    n.link(top.outputs[0], last.inputs[1])
    n.link(foam.outputs[0], last.inputs[2])
    bump = n.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.35
    bump.inputs["Distance"].default_value = 0.25
    n.link(n.math("ADD", n.noise(0.35, 3), n.math("MULTIPLY", n.noise(1.7, 5), 0.35)), bump.inputs["Height"])
    for s in (glass, gloss, fres):
        n.link(bump.outputs[0], s.inputs["Normal"])
    n.link(last.outputs[0], n.nt.nodes["Material Output"].inputs["Surface"])
    me.materials.append(n.mat)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("sea", me))


def tree(name):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{D}/ph/{name}/{name}.gltf")
    new = [o for o in bpy.data.objects if o not in before]
    # The scans' leaves are photographed flat; in full sun they are lighter and let light through.
    for m in {m for o in new if o.type == "MESH" for m in o.data.materials if m and "leaves" in m.name}:
        nt = m.node_tree
        b = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if b and b.inputs["Base Color"].links and "lit" not in nt.nodes:
            lit = nt.nodes.new("ShaderNodeMix")
            lit.name = "lit"
            lit.data_type, lit.blend_type = "RGBA", "MULTIPLY"
            lit.inputs["Factor"].default_value = 1.0
            lit.inputs["B"].default_value = (2.1, 2.2, 1.6, 1)
            nt.links.new(b.inputs["Base Color"].links[0].from_socket, lit.inputs["A"])
            nt.links.new(lit.outputs["Result"], b.inputs["Base Color"])
    # Files hold several trees side by side: each stays its own.
    out = []
    for o in [o for o in new if o.type == "MESH"]:
        o.data.transform(o.matrix_world)
        co = np.empty(len(o.data.vertices) * 3, "f")
        o.data.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        low = co[co[:, 2] < co[:, 2].min() + 0.4]
        o.data.transform(mathutils.Matrix.Translation((-low[:, 0].mean(), -low[:, 1].mean(), -co[:, 2].min())))
        if name == "island_tree_03":  # scanned with a plate of soil round its foot
            bm = bmesh.new()
            bm.from_mesh(o.data)
            bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < 0.3 and v.co.xy.length > 0.3], context="VERTS")
            bm.to_mesh(o.data)
            bm.free()
        out.append((o.data, float(np.ptp(co[:, 2]))))
    for o in new:
        bpy.data.objects.remove(o)
    return out


def main():
    src, out = ARGV[0], ARGV[1]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    d = json.load(open(src))
    w, h, table = d["w"], d["h"], d["table"]
    rock = arg("--rock", d.get("rock") or "granite")
    cells = np.array([(c + [0] * 9)[:9] for c in d["cells"]], "f").reshape(h, w, 9)
    skin = np.array([np.nan if v is None else v for v in d["skin"]], "f").reshape(h + 1, w + 1) if d.get("skin") else np.full((h + 1, w + 1), np.nan, "f")
    z = ground(d, cells, skin, rock)
    sea(d, cells)
    falls(d)
    at = lambda x, y: float(z[min(max(int(y - d["y"]), 0), h), min(max(int(x - d["x"]), 0), w)])

    def point(text, over_ground):
        x, y, v = text.lstrip("@").split(",")
        x, y, v = float(x), float(y), float(v)
        return (x, y, v + (max(at(x, y), table) if over_ground and not text.startswith("@") else table))

    cam = mathutils.Vector(point(arg("--cam"), True))
    look = mathutils.Vector(point(arg("--look"), False))
    ahead = (look - cam).normalized()

    def seen(x, y, near, far):
        v = mathutils.Vector((x - cam.x, y - cam.y))
        r = v.length
        return r < near or (r < far and v.normalized().dot(ahead.xy.normalized()) > 0.55)

    rnd = random.Random(3)
    plants = {}

    def plant(pool):
        pid, count = pool[rnd.randrange(len(pool))]
        if pid not in plants:
            names = [f"{pid}_{k}" for k in range(count)]
            found = library(f"{D}/plants/{pid}.blend", names)
            full = max(len(me.polygons) for me in found)
            plants[pid] = [me for me in found if len(me.polygons) >= 0.35 * full]  # whole plants, no single leaves
            mat = leaf_material(pid)
            for me in plants[pid]:
                me.materials.append(mat)
        return rnd.choice(plants[pid])

    names = d["names"]
    scans, trees = {}, {}
    count = 0
    kit = {}
    if arg("--old-kit"):
        kit = old_kit(arg("--old-kit"), {names[p[0]] for p in d["pieces"] if names[p[0]] not in SCANS and seen(p[6], p[7], 25, 160)})
    for p in d["pieces"]:
        kind, x, y = names[p[0]], p[6], p[7]
        far = 700 if kind in SCANS else 160 if kind in kit else 130 if "Fern" in kind or "Taro" in kind or "Ginger" in kind else 400 if kind.startswith("CliffPlant") else 0
        if not far or not seen(x, y, 25, far):
            continue
        rot = mathutils.Matrix.Rotation(math.radians(p[9]), 3, "Z") @ mathutils.Matrix.Rotation(math.radians(p[13]), 3, "X")
        if kind in SCANS:
            if kind not in scans:
                me = library(f"{D}/kit/{SCANS[kind]}.blend", [SCANS[kind]])[0]
                me.transform(mathutils.Matrix.Translation([-v for v in ORIGIN[kind]]))
                me.materials.append(scan_material(SCANS[kind], table, rock))
                me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
                scans[kind] = me
            ob = bpy.data.objects.new(kind, scans[kind])
            ob.matrix_world = mathutils.Matrix.Translation((x, y, p[8])) @ rot.to_4x4() @ mathutils.Matrix.Diagonal((-p[10] if p[1] & 1 else p[10], p[11], p[12], 1))
            bpy.context.scene.collection.objects.link(ob)
            count += 1
        elif kind in kit:
            ob = place(kit[kind], (0, 0, 0), None, None)
            ob.matrix_world = mathutils.Matrix.Translation((x, y, p[8])) @ rot.to_4x4() @ mathutils.Matrix.Diagonal((-p[10] if p[1] & 1 else p[10], p[11], p[12], 1))
        elif kind.startswith("CliffPlant_Tree"):
            grow(trees, rnd, (x, y, p[8]), p[10], rot)
        elif kind.startswith("CliffPlant"):
            place(plant(SHRUBS), (x, y, p[8]), rot.to_quaternion(), (p[10],) * 3)
        else:
            place(plant(FERNS), (x, y, p[8]), rot.to_quaternion(), (p[10],) * 3)
    print("scans in view", count, flush=True)
    # The map's own plants: trees far out, bushes and grass near.
    clearing = float(arg("--clearing", "45"))  # no trees or bushes this close to the camera
    for q in [] if "--bare" in ARGV else d.get("plants", []):
        name, x, y, growth = q[0], q[1] + rnd.random(), q[2] + rnd.random(), q[3]
        g = at(x, y)
        if name.startswith("Plant_Tree"):
            if seen(x, y, 40, 420) and math.hypot(x - cam.x, y - cam.y) > clearing:
                grow(trees, rnd, (x, y, g - 0.1), 0.35 + 0.75 * growth, None)
        elif name in ("Plant_Grass", "Plant_TallGrass"):
            if seen(x, y, 6, 38):
                place(plant(GRASSES), (x, y, g - 0.03), mathutils.Euler((0, 0, rnd.uniform(0, 6.3))), (rnd.uniform(0.7, 1.5),) * 3)
        elif seen(x, y, 8, 120) and math.hypot(x - cam.x, y - cam.y) > min(8, clearing):
            place(plant(SHRUBS), (x, y, g - 0.05), mathutils.Euler((0, 0, rnd.uniform(0, 6.3))), (rnd.uniform(0.8, 1.7),) * 3)
    world = bpy.data.worlds.new("w")
    s = bpy.context.scene
    s.world = world
    nt = world.node_tree
    elevation, azimuth = (float(v) for v in arg("--sun", "46,-35").split(","))
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(f"{D}/ph/{arg('--sky', 'kloofendal_48d_partly_cloudy_puresky')}.hdr")
    spin = nt.nodes.new("ShaderNodeMapping")
    spin.inputs["Rotation"].default_value = (0, 0, math.radians(float(arg("--spin", "0"))))
    nt.links.new(nt.nodes.new("ShaderNodeTexCoord").outputs["Generated"], spin.inputs["Vector"])
    nt.links.new(spin.outputs[0], env.inputs["Vector"])
    nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = 1.15
    # The sky photo carries its own sun; a lamp adds to it where the shot asks for one.
    lamp = float(arg("--lamp", "3.0"))
    if lamp > 0:
        sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        sun.data.energy = lamp
        sun.data.angle = math.radians(0.6)
        sun.data.color = (1.0, 0.94, 0.84)
        a, e = math.radians(azimuth), math.radians(elevation)
        sun.rotation_euler = mathutils.Vector((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e))).to_track_quat("Z", "Y").to_euler()
        s.collection.objects.link(sun)
    for text in arg("--torches", "").split(";"):
        if text:
            lit = bpy.data.objects.new("torch", bpy.data.lights.new("torch", "POINT"))
            lit.location = point(text, True) if text.startswith("@") else point("@" + text, True)
            lit.data.energy, lit.data.shadow_soft_size, lit.data.color = 260, 0.12, (1.0, 0.72, 0.42)
            s.collection.objects.link(lit)
    c = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    s.collection.objects.link(c)
    s.camera = c
    c.location = cam
    c.rotation_euler = (look - cam).to_track_quat("-Z", "Y").to_euler()
    c.data.lens = float(arg("--lens", "26"))
    c.data.clip_end = 20000
    s.render.engine = "CYCLES"
    s.cycles.samples = int(arg("--samples", "48"))
    s.cycles.use_denoising = True
    s.cycles.max_bounces = 6
    s.cycles.transparent_max_bounces = 40
    s.cycles.adaptive_threshold = 0.04
    s.view_settings.view_transform = "AgX"
    s.view_settings.look = "AgX - Medium High Contrast"
    s.view_settings.exposure = float(arg("--exposure", "0.2"))
    s.render.resolution_x, s.render.resolution_y = (int(v) for v in arg("--size", "1280x720").split("x"))
    s.render.image_settings.file_format = "JPEG"
    s.render.image_settings.quality = 93
    s.render.filepath = os.path.abspath(out)
    bpy.ops.render.render(write_still=True)


def grow(trees, rnd, loc, size, rot):
    name = TREES[rnd.randrange(len(TREES))]
    if name not in trees:
        trees[name] = tree(name)
    me, tall = trees[name][rnd.randrange(len(trees[name]))]
    k = size * rnd.uniform(7, 13) / max(tall, 0.5)
    place(me, loc, mathutils.Euler((0, 0, rnd.uniform(0, 6.3))), (k, k, k))


main()
