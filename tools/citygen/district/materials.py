"""Materials for the district renders: free photo scans (Poly Haven) projected in world space, then aged by rule.

Per-instance numbers come from the placement: `seed` 0..1, `style` a palette index, `lit` 0..1, `yaw` in radians.
"""
import glob
import json
import math
import os

import bpy
import numpy as np

import nc_materials
import street_set

EMBLEM = os.environ.get("RIM3D_EMBLEM", "/work/emblem")   # the emblem's pictures: project files bhmdtz/emblem
SCANS = os.environ.get("RIM3D_SCANS", "/work/ph")

# A wall's own scan is whole: no holes, no stripes, no moss in it, or the same hole shows on every house. What the years do to it is
# the second scan's, and shows only where a wall is damaged. The tint takes the scan's own colour to the one meant; then how much of the
# years' dirt it still shows (somebody washes the Concord's stone), and how it was built (`made`). The colours are those of the concept art,
# layout A: concrete, brick, sand and weathered paint.
FINISHES = [("grey_plaster_03", "worn_plaster_wall", (0.96, 1.05, 1.03), 1, 1),  # render, greige
            ("concrete_wall_008", "worn_mossy_plasterwall", (0.44, 0.19, 0.15), 1, 4),  # bare brick
            ("concrete_layers_02", "cracked_concrete_wall", (1.13, 0.99, 0.79), 1, 2),  # board-marked concrete, pale
            ("grey_plaster_03", "worn_plaster_wall", (1.07, 0.97, 0.63), 1, 1),  # render, faded ochre
            ("concrete_wall_005", "concrete_wall_007", (1.36, 1.50, 1.57), 1, 3),  # cast panels, grey
            ("concrete_wall_008", "worn_plaster_wall", (0.90, 0.54, 0.54), 1, 5),  # painted block, faded brick red
            ("concrete_layers_02", "cracked_concrete_wall", (0.66, 0.60, 0.51), 1, 2),  # board-marked concrete, dark
            ("concrete_wall_008", "peeling_painted_wall", (0.67, 0.82, 0.87), 1, 5),  # painted block, faded sage
            ("concrete_wall_007", "concrete_wall_008", (1.94, 1.95, 2.06), 0.3, 3),  # cast stone, ivory
            ("grey_plaster_03", "concrete_wall_007", (1.58, 1.81, 2.04), 0.28, 1),  # render, white
            ("concrete_wall_005", "concrete_wall_008", (1.77, 1.87, 1.88), 0.4, 3),  # cast panels, ash
            ("concrete_layers_02", "concrete_wall_007", (1.89, 1.66, 1.28), 0.36, 2),  # board-marked, sand
            ("painted_concrete_02", "concrete_wall_008", (1.79, 2.21, 2.04), 0.4, 5),  # painted block, sea green
            ]

LORRIES = [(.42, .27, .07), (.07, .15, .2), (.3, .075, .04), (.13, .19, .12), (.4, .37, .29), (.2, .22, .22), (.36, .16, .05)]  # ochre, faded blue, oxide red, green, cream, grey, orange
CARS = [(.6, .57, .5), (.022, .024, .028), (.24, .018, .016), (.025, .06, .15), (.2, .22, .22), (.42, .33, .16), (.03, .1, .06), (.008, .15, .17), (.45, .11, .015), (.11, .02, .1)]  # stone white, black, wine, harbour blue, grey, sand, bottle green, petrol, burnt orange, plum
CLOTHS = [(.62, .55, .42), (.5, .43, .33), (.36, .08, .06), (.5, .3, .14), (.1, .16, .3), (.34, .35, .33), (.6, .42, .16), (.2, .27, .17), (.66, .6, .5), (.36, .13, .2)]
SHIRTS = [(.66, .6, .48), (.5, .5, .34), (.62, .55, .44), (.26, .05, .05), (.7, .66, .56), (.2, .34, .42), (.62, .5, .2), (.18, .28, .2), (.6, .57, .5), (.3, .1, .22)]  # sun-bleached linen, olive, wine, sea colours; nothing near a skin tone, or people look undressed
TARPS = [(.5, .06, .04), (.62, .33, .06), (.05, .14, .36), (.05, .2, .22), (.6, .26, .05)]
SHEETS = [(.5, .5, .48), (.34, .15, .07), (.18, .3, .3), (.42, .38, .3), (.3, .08, .05)]
SHUTTERS = [(.42, .43, .4), (.1, .22, .26), (.3, .07, .04), (.16, .24, .14), (.4, .3, .13), (.3, .32, .34)]
SIGNS = [(.05, .46, .22), (.85, .07, .035), (.95, .36, .045), (.04, .36, .34), (.92, .46, .1)]
LANTERNS = [(1.0, .3, .07), (1.0, .22, .045), (1.0, .4, .13), (1.0, .11, .03)]


def scan_files(sid):
    """Colour, packed AO/rough/metal and plain roughness maps of a scan folder, whichever it has."""
    files = sorted(glob.glob(os.path.join(SCANS, sid, "*.jpg")) + glob.glob(os.path.join(SCANS, sid, "textures", "*")))
    if not files:
        raise FileNotFoundError("no scan %s in %s" % (sid, SCANS))
    find = lambda *keys: next((f for f in files if any(k in os.path.basename(f) for k in keys)), None)
    return find("diff", "_col") or files[0], find("_arm"), find("rough")


class Nodes:
    def __init__(self, name):
        self.mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        self.mat.use_nodes = True
        self.t = self.mat.node_tree
        self.t.nodes.clear()
        self.out = self.new("ShaderNodeOutputMaterial")
        self._pos = None

    def new(self, kind, **kw):
        n = self.t.nodes.new(kind)
        for k, v in kw.items():
            setattr(n, k, v)
        return n

    def link(self, a, b):
        self.t.links.new(a, b)

    def set(self, sock, v):
        if hasattr(v, "is_output") or hasattr(v, "links"):
            self.link(v, sock)
        elif isinstance(v, (tuple, list)) and len(v) == 3 and sock.type == "RGBA":
            sock.default_value = (*v, 1)
        else:
            sock.default_value = v

    def attr(self, name, color=False):
        n = self.new("ShaderNodeAttribute", attribute_type="INSTANCER", attribute_name=name)
        return n.outputs["Color" if color else "Fac"]

    def math(self, op, a, b=0.0, c=None, clamp=False):
        n = self.new("ShaderNodeMath", operation=op, use_clamp=clamp)
        self.set(n.inputs[0], a)
        self.set(n.inputs[1], b)
        if c is not None:
            self.set(n.inputs[2], c)
        return n.outputs[0]

    def mix(self, f, a, b, mode="MIX"):
        n = self.new("ShaderNodeMix", data_type="RGBA", blend_type=mode)
        self.set(n.inputs[0], f)
        self.set(n.inputs[6], a)
        self.set(n.inputs[7], b)
        return n.outputs[2]

    def age(self):
        """What detail.wear() found out about this spot: (how strongly something above drips on it, whether it is a rubbed edge)."""
        a = X(self, self.new("ShaderNodeVertexColor", layer_name="Col").outputs[1])
        drop = (a - .1) * 6.0
        w, years = self.worn()
        run = (a > .05) * (a < .65) * (1.0 - drop.step(.1, 2.6)) * ((w * 1.5).min(1.0) * .8 + .2)
        return run, (a > .74) * (a < .86) * years.min(1.0)

    def weathered(self, col, bare=1.9):
        """Runoff under sills, slabs and copings, and edges rubbed bare. Returns the colour and how wet-dark it is."""
        run, edge = self.age()
        p = self.pos()
        thin = X(self, self.ramp(self.noise(p, 1.0, 5, .62, (9.0, 9.0, .2)), .43, .62))
        wide = X(self, self.ramp(self.noise(p, 1.0, 4, .6, (2.2, 2.2, .3)), .4, .62))
        soot = (run * (thin * .62 + wide * .4)).min(.85)
        col = self.mix(soot.s, col, (.05, .043, .034))
        green = run * run * X(self, self.ramp(self.noise(p, 2.4, 5, .7), .52, .66)) * .55
        col = self.mix(green.s, col, (.05, .066, .022))
        chip = edge * X(self, self.ramp(self.noise(p, 9.0, 5, .65), .53, .62))
        col = self.mix((chip * .4).s, col, self.mix(1.0, self.mix(.35, col, (.4, .37, .32)), (bare, bare * .95, bare * .85), "MULTIPLY"))
        return col, soot

    def pos(self):
        """World position turned into the piece's own axes: joins between modules never show."""
        if self._pos is None:
            g = self.new("ShaderNodeNewGeometry")
            r = self.new("ShaderNodeVectorRotate", rotation_type="Z_AXIS", invert=True)
            self.link(g.outputs["Position"], r.inputs["Vector"])
            self.link(self.attr("yaw"), r.inputs["Angle"])
            self._pos = r.outputs[0]
        return self._pos

    def scale(self, vec, s):
        n = self.new("ShaderNodeVectorMath", operation="MULTIPLY")
        self.link(vec, n.inputs[0])
        n.inputs[1].default_value = s if isinstance(s, tuple) else (s, s, s)
        return n.outputs[0]

    def noise(self, vec, scale, detail=3.0, rough=.55, stretch=None):
        n = self.new("ShaderNodeTexNoise")
        self.link(self.scale(vec, stretch) if stretch else vec, n.inputs["Vector"])
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        return n.outputs["Fac"] if "Fac" in n.outputs else n.outputs[0]

    def wobble(self, vec, scale, by):
        """A vector that wanders up to `by` metres either way."""
        t = self.new("ShaderNodeTexNoise", noise_dimensions="3D")
        self.link(vec, t.inputs["Vector"])
        t.inputs["Scale"].default_value = scale
        t.inputs["Detail"].default_value = 2.0
        v = self.new("ShaderNodeVectorMath", operation="MULTIPLY_ADD")
        self.link(t.outputs["Color"], v.inputs[0])
        v.inputs[1].default_value, v.inputs[2].default_value = (2 * by, 2 * by, 0), (-by, -by, 0)
        return v.outputs[0]

    def ramp(self, f, lo, hi, a=0.0, b=1.0):
        n = self.new("ShaderNodeMapRange", clamp=True)
        self.set(n.inputs[0], f)
        for i, v in enumerate((lo, hi, a, b)):
            n.inputs[i + 1].default_value = v
        return n.outputs[0]

    def palette(self, colours, attr="style"):
        n = self.new("ShaderNodeValToRGB")
        n.color_ramp.interpolation = "CONSTANT"
        e = n.color_ramp.elements
        while len(e) < len(colours):
            e.new(1)
        for i, c in enumerate(colours):
            e[i].position = i / len(colours)
            e[i].color = (*c, 1)
        self.link(self.math("DIVIDE", self.math("ADD", self.attr(attr), .5), len(colours)), n.inputs[0])
        return n.outputs[0]

    def palette_at(self, f, colours):
        """One of a few colours by a number 0..1."""
        r = self.new("ShaderNodeValToRGB")
        r.color_ramp.interpolation = "CONSTANT"
        e = r.color_ramp.elements
        while len(e) < len(colours):
            e.new(1.0)
        for i, c in enumerate(colours):
            e[i].position = i / len(colours)
            e[i].color = (*c, 1)
        self.link(f, r.inputs[0])
        return r.outputs[0]

    def image(self, path, vec, data=False, box=True):
        n = self.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(path, check_existing=True)
        if data:
            n.image.colorspace_settings.name = "Non-Color"
        if box:
            n.projection = "BOX"
            n.projection_blend = .2
        self.link(vec, n.inputs["Vector"])
        return n.outputs["Color"]

    def scan(self, sid, tile, vec=None, rough=True):
        v = self.scale(vec or self.pos(), 1.0 / tile)
        diff, arm, plain = scan_files(sid)
        r = None
        if rough and plain:
            r = self.image(plain, v, True)
        elif rough and arm:
            s = self.new("ShaderNodeSeparateColor")
            self.link(self.image(arm, v, True), s.inputs[0])
            r = s.outputs[1]
        elif rough:
            r = self.math("ADD", .75, 0.0)
        return self.image(diff, v), r

    def bump(self, height, strength=.4, dist=.02, normal=None):
        n = self.new("ShaderNodeBump")
        self.set(n.inputs["Strength"], strength)
        n.inputs["Distance"].default_value = dist
        self.link(height, n.inputs["Height"])
        if normal:
            self.link(normal, n.inputs["Normal"])
        return n.outputs[0]

    def bsdf(self, colour, rough=.6, metal=0.0, normal=None, spec=.5, emit=None, strength=0.0, alpha=None, sheen=0.0, finish=True):
        n = self.new("ShaderNodeBsdfPrincipled")
        self.set(n.inputs["Base Color"], colour)
        self.set(n.inputs["Roughness"], rough)
        self.set(n.inputs["Metallic"], metal)
        self.set(n.inputs["Specular IOR Level"], spec)
        if normal:
            self.link(normal, n.inputs["Normal"])
        if emit is not None:
            self.set(n.inputs["Emission Color"], emit)
            self.set(n.inputs["Emission Strength"], strength)
        if alpha is not None:
            self.set(n.inputs["Alpha"], alpha)
        if finish:
            self.link(n.outputs[0], self.out.inputs[0])
        return n.outputs[0]

    def z(self):
        s = self.new("ShaderNodeSeparateXYZ")
        g = self.new("ShaderNodeNewGeometry")
        self.link(g.outputs["Position"], s.inputs[0])
        return s.outputs[2]

    def worn(self):
        """How worn this one is, 0 to 1, and what the years did by it (as `years` in the game's surface)."""
        a = X(self, self.attr("wear"))
        w = (a > .5) * (a - 1.0) + (a < .5) * .6
        return w, w * 1.13 + .12

    def calm(self, col, sid, tile, vec=None):
        """The scan without its own clouds: whole render has none as big as a man."""
        diff = scan_files(sid)[0]
        name = "calm_" + sid
        if name not in bpy.data.images:
            src = bpy.data.images.load(diff, check_existing=False)
            src.scale(16, 16)
            px = np.empty(16 * 16 * 4, dtype=np.float32)
            src.pixels.foreach_get(px)
            px = px.reshape(-1, 4)
            px[:, :3] = np.clip(.5 * px[:, :3].mean(0) / np.maximum(px[:, :3], .02), 0, 1)
            small = bpy.data.images.new(name, 16, 16, float_buffer=True, is_data=True)
            small.pixels.foreach_set(px.ravel())
            small.pack()
            bpy.data.images.remove(src)
        n = self.new("ShaderNodeTexImage", projection="BOX", projection_blend=.2, interpolation="Cubic")
        n.image = bpy.data.images[name]
        self.link(self.scale(vec or self.pos(), 1.0 / tile), n.inputs["Vector"])
        w, _ = self.worn()
        keep = (1.0 - w.step(.4, .9) * .7) * .8
        return self.mix(keep.s, col, self.mix(1.0, col, self.mix(1.0, n.outputs["Color"], (2, 2, 2), "MULTIPLY"), "MULTIPLY"))

    def hue(self, col, amount=.03, value=.25):
        """Small per-instance shift so repeats never match."""
        n = self.new("ShaderNodeHueSaturation")
        self.link(col, n.inputs["Color"])
        s = self.attr("seed")
        self.link(self.math("ADD", .5 - amount, self.math("MULTIPLY", s, 2 * amount)), n.inputs["Hue"])
        a = X(self, self.attr("shade"))  # one tone for the whole house (CityDistrictStory.cpp)
        a = (a > .5) * (a - 1.0) + (a < .5) * .5
        self.link((a * (2 * value) + (1 - value)).s, n.inputs["Value"])
        return n.outputs[0]

    def grime(self, col, amount=1.0, base=True):
        """Rain streaks, soot under ledges, damp and algae near the ground: as much as this one is worn."""
        by = (self.worn()[1] * amount).s
        p = self.pos()
        streak = self.ramp(self.noise(p, 1.0, 5, .62, (3.1, 3.1, .16)), .47, .68)
        blotch = self.ramp(self.noise(p, .55, 5, .65), .45, .7)
        col = self.mix(self.math("MULTIPLY", streak, self.math("MULTIPLY", by, .72)), col, (.07, .055, .04), "MIX")
        col = self.mix(self.math("MULTIPLY", blotch, self.math("MULTIPLY", by, .55)), col, (.32, .27, .2), "MULTIPLY")
        moss = self.math("MULTIPLY", self.ramp(self.noise(p, 1.7, 6, .7, (1, 1, .45)), .58, .7), self.math("MULTIPLY", by, .55))
        col = self.mix(moss, col, (.055, .07, .025))
        rust = self.math("MULTIPLY", self.ramp(self.noise(p, 1.0, 4, .6, (5.3, 5.3, .22)), .62, .74), self.math("MULTIPLY", by, .6))
        col = self.mix(rust, col, (.2, .075, .025))
        if base:
            z = self.z()
            wet = self.math("MULTIPLY", self.ramp(self.math("ADD", z, self.math("MULTIPLY", self.noise(p, .9), 1.6)), .7, 2.4, 1, 0), (self.worn()[1] * .7).min(.8).s)
            col = self.mix(wet, col, (.3, .27, .2), "MULTIPLY")
        return col


def lum(n, col):
    b = n.new("ShaderNodeRGBToBW")
    n.link(col, b.inputs[0])
    return b.outputs[0]


def made(n, col, make, tint_grey=(.36, .345, .31)):
    """How the wall was built, which shows on a sound one too; the same as `Make` in the game's surface (DistrictArtCommandlet.cpp):
    1 render on a frame, 2 concrete poured between boards, 3 cast panels, 4 bare brick between concrete posts, 5 painted blocks.
    Returns the colour and the relief in metres."""
    g = n.new("ShaderNodeNewGeometry")
    pos, nor = n.new("ShaderNodeSeparateXYZ"), n.new("ShaderNodeSeparateXYZ")
    n.link(g.outputs["Position"], pos.inputs[0])
    n.link(g.outputs["True Normal"], nor.inputs[0])
    px, py, high = (X(n, pos.outputs[i]) for i in range(3))
    nx, ny, nz = (X(n, nor.outputs[i]) for i in range(3))
    long = (nx * nx + ny * ny + 1e-6).pow(.5)
    along = (py * nx - px * ny) / long
    up = 1.0 - nz.abs().step(.4, .8)
    a = X(n, n.attr("shade"))
    slip = (((a > .5) * (a - 1.0) + (a < .5) * .5) * 97.0).floor()
    wear = n.worn()[0]
    level = (high - 3.6) / 3.0
    below = (1.0 - level.fract()) * 3.0
    seam = below.min(3.0 - below)

    def vec(x, y, z):
        c = n.new("ShaderNodeCombineXYZ")
        for i, v in enumerate((x, y, z)):
            n.set(c.inputs[i], v.s if isinstance(v, X) else float(v))
        return c.outputs[0]

    def dice(x, y, z):
        w = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")
        n.link(vec(x, y, z), w.inputs["Vector"])
        return X(n, w.outputs["Value"])

    def rough(x, y, z, detail=3.0):
        return X(n, n.noise(vec(x, y, z), 1.0, detail, .5))

    def edge(v, size=1.0):  # how far to the nearest border of a cell
        f = v.fract()
        return f.min(1.0 - f) * size

    def less(v, lo, hi):
        return 1.0 - v.step(lo, hi)
    tone, line, lift = X(n, n.math("ADD", 1.0, 0.0)), X(n, n.math("ADD", 0.0, 0.0)), X(n, n.math("ADD", 0.0, 0.0))
    if make == 1:
        tone = tone * (1.0 + (rough(along * .9, high * 3.4, slip) - .5) * .10)
        cut = edge(along / 5.1 + .87, 5.1)
        line = (less(cut, .006, .014) * .6).max(less((seam - .11).abs(), .008, .016) * .7)
        band = less(seam, .1, .112)
        tone, lift = tone * (1.0 + band * .10), band * .012
    elif make == 2:
        board = high / .17
        butt = along / 2.9 + dice(board.floor(), slip, 3.0)
        tone = tone * (1.0 + (dice(board.floor(), butt.floor(), slip) - .5) * .26)
        half = (level * 2.0).floor()
        tone = tone * (1.0 + (dice(half, (along / 5.8 + half * .37).floor(), slip + 5.0) - .5) * .16)
        ledge = edge(board, .17).min(edge(butt, 2.9))
        pour = edge(level * 2.0, 1.5)
        line = (less(ledge, .003, .009) * .55).max(less(pour, .012, .022) * .85)
        tx, tz = ((along / 1.45).fract() - .5) * 1.45, ((level * 2.0 + .5).fract() - .5) * 1.5
        line = line.max(less((tx * tx + tz * tz).pow(.5), .014, .022))
        lift = ((board * .5).fract() < .5) * .0015
    elif make == 3:
        cx = along / 3.0 + ((level * .5).fract() > .5) * .5
        pick = dice(cx.floor(), level.floor(), slip)
        tone = tone * (1.0 + (pick - .5) * .22)
        col = n.mix(1.0, col, n.mix((pick * 7.0).fract().s, (1.02, 1.0, .96), (.98, 1.0, 1.03)), "MULTIPLY")
        ex, ez = edge(cx, 3.0), edge(level, 3.0)
        line = less(ex.min(ez), .009, .017)
        bx, bz = (ex - .22).abs(), (ez - .22).abs()
        line = line.max(less((bx * bx + bz * bz).pow(.5), .022, .032) * .5)
        lift = ex.min(ez).step(.012, .04) * .008
    else:
        wide, tall = (.25, .077) if make == 4 else (.41, .2)
        v = high / tall
        u = along / wide + ((v.floor() * .5).fract() > .25) * .5
        one = dice(u.floor(), v.floor(), slip)
        bed = less(edge(u, wide).min(edge(v, tall)), .004, .009)
        post = less(seam, .16, .17).max(less(edge(along / 4.3 + .21, 4.3), .17, .18))
        bare = 1.0 - post
        if make == 4:
            tone = tone * (1.0 + (one - .5) * bare * .75)
            col = n.mix(((one > .72) * bare).s, col, n.mix(1.0, col, (1.12, .94, .86), "MULTIPLY"))
            fine, _ = n.scan("concrete_wall_008", 2.6, n.pos(), rough=False)
            grey = (X(n, lum(n, fine)) * 1.8 + .45).s
            col = n.mix(post.max(bed * .75).s, col, n.mix(1.0, tint_grey, grey, "MULTIPLY"))
            tone = tone * (1.0 + (rough(along * .5, high * .5, slip) - .5) * .3)
        else:
            tone = tone * (1.0 + (one - .5) * bare * .11) * (1.0 - post * .13)
            line = bed * bare * .45
        lift = (1.0 - bed) * bare * .004 + post * .012
    # mended places: rolled or trowelled over square, in the nearest tone somebody had
    sx = along / 3.7
    sz = high / 2.6 + sx.floor() * .3
    take, big = dice(sx.floor(), sz.floor(), slip + 11.0), dice(sx.floor(), sz.floor(), slip + 12.0)
    wave = (rough(along * 5.0, high * 5.0, 4.0, 0.0) - .5) * .05
    ox = (sx.fract() - .5).abs() * 3.7 + wave - (big * 1.1 + .5)
    oz = (sz.fract() - .5).abs() * 2.6 + wave - (big * .75 + .4)
    patch = (take > .8) * less(ox.max(oz), 0.0, .022)
    tone = tone * (1.0 + patch * ((take > .9) * .25 - .12))
    # the sun bleaches what no roof shades; broad, faint clouds of weather
    sun = high.step(2.0, 16.0) * .5 + rough(along * .12, high * .1, slip) * .5
    tone = tone * (.93 + sun * .2) * (1.0 + (rough(along * .34, high * .2, slip + 3.0) - .5) * .48)
    col = n.mix((sun * .22).s, col, n.mix(1.0, (1.03, 1.0, .95), lum(n, col), "MULTIPLY"))
    # water runs from each floor's edge, in some places and not in others; feet and rain dirty the lowest half metre
    runs = rough(along * 5.5, high * .16, slip).step(.5, .68) * rough(along * .55, level.floor(), slip, 0.0).step(.5, .63) * less(below, .15, 1.7)
    splash = less(high + (rough(along * 1.7, high, 2.0) - .5) * .5, .1, .75)
    out = n.mix(1.0, col, tone.s, "MULTIPLY")
    worn = (wear * 1.5).min(1.0)
    out = n.mix((runs * (.35 + worn * .55)).s, out, n.mix(1.0, out, (.42, .38, .33), "MULTIPLY"))
    out = n.mix((splash * (.5 + worn * .5)).s, out, n.mix(1.0, out, (.62, .58, .5), "MULTIPLY"))
    out = n.mix(1.0, out, (1.0 - line * .6).s, "MULTIPLY")
    return n.mix(up.s, col, out), (lift - line * .006) * up


def plaster(name, i):
    n = Nodes(name)
    a, b, tint = FINISHES[i][:3]
    dirt = FINISHES[i][3] if len(FINISHES[i]) > 3 else 1.0
    p = n.pos()
    ca, ra = n.scan(a, 2.6, p)
    ca = n.calm(ca, a, 2.6, p)
    hurt = n.worn()[0].step(.45, .9)  # bare patches and cracks: only where something happened
    cb, _ = n.scan(b, 3.4, p, rough=False)
    ca = n.mix(1.0, ca, tuple(1.35 * t for t in tint), "MULTIPLY")  # sun-bleached: dusk leaves little of it
    cb = n.mix(1.0, cb, tuple(1.35 * t for t in (tint if dirt < 1 else (.8, .72, .6))), "MULTIPLY")
    mask = n.ramp(n.math("ADD", n.noise(p, .42, 6, .68), n.math("MULTIPLY", lum(n, ca), .18)), .56, .62)
    mask = (X(n, mask) * hurt).s
    col = n.mix(mask, ca, cb)
    if dirt < 1:  # whole render: the second scan only lends it patches of tone
        mask = n.math("MULTIPLY", mask, .35)
        col = n.mix(mask, ca, cb)
    near_rim = X(n, n.ramp(n.math("ADD", n.noise(p, .42, 6, .68), n.math("MULTIPLY", lum(n, ca), .18)), .535, .56)) * (1.0 - X(n, mask))
    crack = (1.0 - (X(n, n.noise(p, .32, 7, .56)) - .5).abs().step(.0, .0022)) * X(n, n.ramp(n.noise(p, .35, 3), .53, .6))
    col = n.mix((near_rim * hurt * .3 * dirt).s, col, (.75, .7, .6))
    crack = crack * hurt
    col = n.mix((crack * .8 * dirt).s, col, (.05, .042, .035))
    col = n.hue(col, .02, .22)
    col, built = made(n, col, FINISHES[i][4])
    col = n.grime(col, (1.0 + .15 * (i % 3)) * dirt)
    built = n.bump(built.s, 1.0, 1.0)
    relief = n.bump((X(n, mask) * -1.0 - crack * .7).s, .8 * dirt, .02, built)
    aged, _ = n.weathered(col)
    col = n.mix(dirt, col, aged) if dirt < 1 else aged
    n.bsdf(col, n.math("MULTIPLY", ra, .85), normal=n.bump(lum(n, col), .55, .03, relief), spec=.35)


def scan_mat(name, sid, tile, tint=(1, 1, 1), rough=.85, metal=0.0, grime=.6, palette=None, strength=.5, base=False, spec=.4, worn=.5):
    n = Nodes(name)
    col, r = n.scan(sid, tile)
    if palette:
        paint = n.palette(palette)
        wear = n.ramp(n.noise(n.pos(), 2.2, 6, .7), worn, worn + .12)
        wear = (X(n, wear) * (n.worn()[0] * 1.4).min(1.0)).s
        painted = n.mix(.8, col, paint, "MULTIPLY")
        painted = n.mix(.55, painted, paint)
        col = n.mix(wear, painted, col)
    col = n.hue(n.mix(1.0, col, tint, "MULTIPLY"), .015, .2)
    col = n.mix(1.0, col, n.new("ShaderNodeVertexColor", layer_name="Col").outputs[0], "MULTIPLY")  # as the game's surface does: tints and weather.py's ageing
    if grime:
        col = n.grime(col, grime, base)
        col, _ = n.weathered(col, 2.6 if metal else 1.9)
    n.bsdf(col, n.math("MULTIPLY", r, rough), metal, n.bump(lum(n, col), strength, .015), spec)


def lacquer(name, palette, coat=1.0, film=1.0):
    """Car and scooter paint: colour under a clear coat, so a lamp draws one clean line along a side. Dirt has its causes only: what the wheels
    throw up lies low, dust lies on what faces up (rain has spotted it), rubbed edges are chipped to primer. Unreal: DistrictArtLacquerCode."""
    n = Nodes(name)
    p, (w, years) = n.pos(), n.worn()
    g = n.new("ShaderNodeNewGeometry")
    up = n.new("ShaderNodeSeparateXYZ")
    n.link(g.outputs["Normal"], up.inputs[0])
    up, z = X(n, up.outputs[2]), X(n, n.z())
    v = lambda scale, detail=3: X(n, n.noise(p, scale, detail, .5))
    vc = n.new("ShaderNodeVertexColor", layer_name="Col")
    col = n.mix(1.0, n.palette(palette), vc.outputs[0], "MULTIPLY")
    col = n.mix(1.0, col, (.9 + .2 * v(.6)).s, "MULTIPLY")  # an old repair a shade off, seen only along a panel
    mist = (1.0 - (z + .35 * (v(2.6) - .5)).step(.1, .5)) * (.35 + .65 * v(9.0, 4)) * years.min(1.0) * film
    dust = up.step(.45, .95) * (.3 + .7 * v(5.0, 4).step(.35, .7)) * years.min(1.0) * film
    spots = v(38.0, 1).step(.62, .7) * dust
    age = X(n, vc.outputs[1])
    chip = (age > .74) * (age < .86) * v(17.0, 4).step(.6, .66) * years.min(1.0)
    col = n.mix((mist * .45).s, col, (.13, .115, .095))
    col = n.mix((dust * .06).s, col, (.3, .28, .25))
    col = n.mix((chip * .85).s, col, (.2, .19, .18))
    fine = n.bump((v(260.0, 1) * .3 + v(30.0, 2) * .7).s, .03, .002)  # orange peel
    shader = n.bsdf(col, (.36 + .3 * mist).s, ((1.0 - mist) * (1.0 - chip) * .35).s, fine, .5)
    b = shader.node
    n.set(b.inputs["Coat Weight"], ((1.0 - chip) * coat).s)
    n.set(b.inputs["Coat Roughness"], (.04 + mist * .34 + dust * .05 + spots * .12).s)
    n.link(fine, b.inputs["Coat Normal"])


def picture_mat(name, diff, orm, nor, metal=True, emissive=None, power=1.0, spec=.5, sheet=False, live=False, cut=False):
    """A surface with its own pictures, laid by the piece's UVs (the Concord's emblem, the ship's plate). ORM: shade, roughness, metal.
    sheet: the far city's walls (wall_sheet.py). The instance's style, 0 to 7, picks one of eight rows, and blue in the ORM is window
    glass with a room behind it: about one in five lit after dark, with `power`. Unreal has the same sums in DistrictArtPhotoCode.
    live: the game can put a live picture on it (M_DistrictScreen). cut: the colour picture's alpha cuts it out."""
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    if sheet:
        at, down = n.new("ShaderNodeCombineXYZ"), n.new("ShaderNodeVectorMath", operation="SUBTRACT")
        n.link((X(n, n.attr("style")) / 8.0).s, at.inputs[1])
        n.link(uv.outputs[0], down.inputs[0])
        n.link(at.outputs[0], down.inputs[1])
        uv = down

    def picture(f, plain):
        i = n.new("ShaderNodeTexImage")
        path = os.path.join(EMBLEM, f)
        if os.path.exists(path):
            i.image = bpy.data.images.load(path, check_existing=True)
            if plain:
                i.image.colorspace_settings.name = "Non-Color"
        n.link(uv.outputs[0], i.inputs[0])
        clear[f] = i.outputs[1]
        return i.outputs[0]
    clear = {}
    s = n.new("ShaderNodeSeparateColor")
    n.link(picture(orm, True), s.inputs[0])
    bump = n.new("ShaderNodeNormalMap")
    n.link(picture(nor, True), bump.inputs["Color"])
    col = n.mix(1.0, picture(diff, False), n.new("ShaderNodeVertexColor", layer_name="Col").outputs[0], "MULTIPLY")
    if sheet:
        col = n.hue(col, .02, .3)
        part, up = n.new("ShaderNodeSeparateXYZ"), n.new("ShaderNodeSeparateXYZ")
        n.link(uv.outputs[0], part.inputs[0])
        n.link(n.pos(), up.inputs[0])
        cell, room = n.new("ShaderNodeCombineXYZ"), n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")
        n.link((X(n, part.outputs[0]) * 25.6).floor().s, cell.inputs[0])
        n.link(((X(n, up.outputs[2]) - .6) / 3.0).floor().s, cell.inputs[1])
        n.link((X(n, n.attr("seed")) * 97.0).floor().s, cell.inputs[2])
        n.link(cell.outputs[0], room.inputs["Vector"])
        on = (X(n, room.outputs["Value"]) < .2) * X(n, s.outputs[2])
        warm = n.mix((X(n, room.outputs["Value"]) * 31.7).fract().s, (1, .5, .2), (1, .74, .46))
        n.bsdf(col, s.outputs[1], 0.0, bump.outputs[0], spec, emit=warm, strength=(on * (.25 + X(n, lum(n, col)) * 9.0) * power).s)
        n.mat.cycles.emission_sampling = "NONE"
        return
    n.bsdf(n.mix(1.0, col, s.outputs[0], "MULTIPLY"), s.outputs[1], s.outputs[2], bump.outputs[0], spec,
           **({"emit": picture(emissive, False), "strength": power} if emissive else {}), **({"alpha": clear[diff]} if cut else {}))


OURS = set()  # the names build_all() made


def advert(name, sheet, cols, rows, calm, hold, power=2.4):
    """A screen that goes through the adverts of a sheet of cols by rows, `hold` seconds each (0: a strip of news that runs along). In the game they
    move (DistrictArtAdvertCode); a picture made here shows each screen one of them."""
    n = Nodes(name)
    uv, part = n.new("ShaderNodeUVMap"), n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], part.inputs[0])
    k = ((X(n, n.attr("seed")) * 97.0).fract() * float(cols * rows)).floor()
    at = n.new("ShaderNodeCombineXYZ")
    n.link(((X(n, part.outputs[0]) + (k / float(cols)).fract() * float(cols)) / float(cols)).s, at.inputs[0])
    n.link((1.0 - (1.0 - X(n, part.outputs[1]) + (k / float(cols)).floor()) / float(rows)).s, at.inputs[1])
    i = n.new("ShaderNodeTexImage")
    path = os.path.join(EMBLEM, sheet)
    if os.path.exists(path):
        i.image = bpy.data.images.load(path, check_existing=True)
    n.link(at.outputs[0], i.inputs[0])
    n.bsdf((.01, .01, .012), .22, emit=i.outputs[0], strength=power)


def lent(slot, folder):
    """The material of a borrowed piece's slot: one of ours by that name, or its own pictures as borrowed.json lists them."""
    if slot in OURS:
        return bpy.data.materials[slot]
    row = json.load(open(os.path.join(folder, "borrowed.json")))["materials"].get(slot)
    name = "LENT_" + slot
    if row is None or name in bpy.data.materials:
        return bpy.data.materials.get(name) or bpy.data.materials["CONC"]
    at = lambda key: os.path.join(folder, "textures", row[key]) if row.get(key) else ""
    if row["glass"]:
        return bpy.data.materials["LITPANE"]
    if not at("diff") or not at("orm") or not at("nor"):
        n = Nodes(name)
        col, r = n.scan("concrete_wall_008", .4)
        n.bsdf(n.hue(n.mix(1.0, col, tuple(2.2 * c for c in row["colour"][:3]), "MULTIPLY"), .015, .2), row["rough"], float(row["metal"]), n.bump(lum(n, col), .4, .01))
        return n.mat
    picture_mat(name, at("diff"), at("orm"), at("nor"), row["metal"], at("emissive") or None, row["glow"], cut=row["alpha"])
    return bpy.data.materials[name]


def glow(name, colour, strength, attr=None, sampling="NONE", palette=None):
    n = Nodes(name)
    c = n.palette(palette) if palette else colour
    s = n.math("MULTIPLY", n.attr(attr), strength) if attr else strength
    n.bsdf((.6, .5, .35), .25, emit=c, strength=s)  # switched off: a pale, dead bulb
    n.mat.cycles.emission_sampling = sampling


class X:
    """A number in a node tree that can be written with plain arithmetic."""
    def __init__(self, n, s):
        self.n, self.s = n, s

    def op(self, kind, *args):
        return X(self.n, self.n.math(kind, self.s, *[v.s if isinstance(v, X) else v for v in args]))

    def __add__(self, o): return self.op("ADD", o)
    def __radd__(self, o): return self.op("ADD", o)
    def __sub__(self, o): return self.op("SUBTRACT", o)
    def __rsub__(self, o): return (self * -1.0) + o
    def __mul__(self, o): return self.op("MULTIPLY", o)
    def __rmul__(self, o): return self.op("MULTIPLY", o)
    def __truediv__(self, o): return self.op("DIVIDE", o)
    def __rtruediv__(self, o): return X(self.n, self.n.math("DIVIDE", o, self.s))
    def __gt__(self, o): return self.op("GREATER_THAN", o)
    def __lt__(self, o): return self.op("LESS_THAN", o)
    def abs(self): return self.op("ABSOLUTE")
    def sin(self): return self.op("SINE")
    def fract(self): return self.op("FRACT")
    def floor(self): return self.op("FLOOR")
    def pow(self, o): return self.op("POWER", o)
    def max(self, o): return self.op("MAXIMUM", o)
    def min(self, o): return self.op("MINIMUM", o)
    def sat(self): return self.op("MAXIMUM", 0.0).op("MINIMUM", 1.0)
    def mix(self, a, b): return a + (b - a) * self          # self is the share of b
    def step(self, lo, hi):
        t = ((self - lo) * (1.0 / (hi - lo))).sat()
        return t * t * (3.0 - 2.0 * t)


def facing(n):
    """How squarely one looks at a surface: 1 straight on, 0 along it."""
    g = n.new("ShaderNodeNewGeometry")
    d = n.new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
    n.link(g.outputs["Normal"], d.inputs[0])
    n.link(g.outputs["Incoming"], d.inputs[1])
    return X(n, d.outputs["Value"]).abs()


def lamp_glass(name, edge, core, dim, hot, panel, ribs=0.0, room=False):
    """Glass with the lamp showing through: hot where the bulb sits, dimmer and deeper in colour towards the rim, with seeds,
    ribs and soot in it. panel: a flat or bellied pane with its own 0..1 UV; round glass goes by the angle one sees it at."""
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    u, v = X(n, s.outputs[0]), X(n, s.outputs[1])
    if panel:  # a tall flame-shaped bulb a hand behind the pane, and its halo in the fluted glass
        du, dv = (u - .5) * 1.0, (v - .46) * .62
        far = (du * du + dv * dv).pow(.5)
        near = (1.0 - (far - .04) / .4).sat().pow(2.4) + (1.0 - far / .13).sat().pow(1.5) * .8
        body = near * (.8 + .2 * (u * 88.0).sin()) + (1.0 - (v - .5).abs() * 1.7).sat() * .12
    else:
        near = facing(n).step(.12, 1.0).pow(2.2)
        body = near
        if ribs:
            body = body * (1.0 - .5 * ((u * ribs).sin() * .5 + .5))
    seeds = n.ramp(n.noise(n.pos(), 60 if panel else 40, 4, .6), .3, .72, .72, 1.12)
    soot = n.ramp(n.noise(n.pos(), 9, 5, .7), .42, .72, 1.0, .55)
    strength = (dim + body * hot) * X(n, seeds) * X(n, soot)
    if room:  # a household's bulb is off when nobody is in
        strength = strength * (X(n, n.attr("lit")) * 2.5).sat()
    n.bsdf((.3, .2, .1), .14, emit=n.mix(near.sat().s, edge, core), strength=strength.s, spec=.6)
    n.mat.cycles.emission_sampling = "FRONT" if panel else "NONE"  # a panel lights what stands before it by itself


def dial_glass(name, strength):
    """Opal glass of a public clock: lamps behind it make soft pools, panes differ a little, soot gathers at the rim and leads."""
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    u, v = X(n, s.outputs[0]) - .5, X(n, s.outputs[1]) - .5
    r = (u * u + v * v).pow(.5) * 2.0
    pools = None
    for x, y, w in ((0, .02, .5), (-.24, .2, .42), (.24, .2, .42), (-.24, -.2, .42), (.24, -.2, .42)):
        d = (u - x) * (u - x) + (v - y) * (v - y)
        p = X(n, n.math("DIVIDE", w, (1.0 + d * 26.0).s))
        pools = p if pools is None else pools + p
    turn = X(n, n.math("ARCTAN2", u.s, v.s)) * (12.0 / (2 * math.pi))
    wn = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="2D")
    cv = n.new("ShaderNodeCombineXYZ")
    n.link((turn + .5).floor().s, cv.inputs[0])
    n.link(((r > .36) + (r > .6) + (r > .88)).s, cv.inputs[1])
    n.link(cv.outputs[0], wn.inputs["Vector"])
    panes = .86 + X(n, wn.outputs["Value"]) * .2
    soot = 1.0 - r.step(.7, 1.02) * .5 - X(n, n.ramp(n.noise(n.pos(), 1.3, 6, .7), .48, .75, 0, .4))
    drip = X(n, n.ramp(n.noise(n.pos(), 1.0, 5, .65, (3.2, 3.2, .16)), .52, .72, 1.0, .72))
    glow = (.34 + pools * .62) * panes * soot.sat() * drip
    n.bsdf((.62, .55, .42), .22, emit=n.mix(glow.step(.2, 1.1).s, (1, .5, .19), (1, .8, .5)), strength=(glow * strength).s, spec=.5)
    n.mat.cycles.emission_sampling = "NONE"


ROAD_MEAN, ROAD_TAR = .05, (2.1, 6.2)   # the first scan's brightness; what lifts the fresh tar's scan to grey, old and new


def ground(name, sid, tile, wet, second=None, dark=.75, slabs=None, grime=None, mix=0.0, under=(.8, .72, .6), tint=None):
    """mix above 0: the second scan lies in patches here (always so in the pictures), and corners carry a tone of their own."""
    n = Nodes(name)
    g = n.new("ShaderNodeNewGeometry")
    p = g.outputs["Position"]
    col, r = n.scan(sid, tile, p)
    if tint:
        col = n.mix(1.0, col, tint, "MULTIPLY")
    if second:
        c2, _ = n.scan(second, tile * 1.3, p, rough=False)
        if mix:
            c2 = n.mix(1.0, c2, under, "MULTIPLY")
        col = n.mix(n.ramp(n.noise(p, .13, 5, .6), .48, .56), col, c2)
    dirt = n.ramp(n.noise(p, .5, 7, .68), .38, .7)
    col = n.mix(n.math("MULTIPLY", dirt, .7 if grime is None else grime), col, (.075, .058, .042), "MIX")
    litter = n.ramp(n.noise(p, 9.0, 4, .7), .66, .72)
    col = n.mix(n.math("MULTIPLY", litter, .5), col, (.12, .09, .05))
    if mix:
        col = n.mix(1.0, col, n.new("ShaderNodeVertexColor", layer_name="Col").outputs[0], "MULTIPLY")
    joint = None
    if slabs:  # flagstones: each its own shade and its own slight tilt, so reflections break up from stone to stone
        bt = n.new("ShaderNodeTexBrick", offset=.5)
        # Worn edges: the joint wanders a finger's width and corners are knocked off.
        worn = n.mix(1.0, n.wobble(p, 2.6, .034), n.wobble(p, 13.0, .017), "ADD")
        warp = n.new("ShaderNodeVectorMath", operation="ADD")
        n.link(p, warp.inputs[0])
        n.link(worn, warp.inputs[1])
        n.link(warp.outputs[0], bt.inputs["Vector"])
        for k, v in (("Scale", 1.0), ("Mortar Size", .013), ("Mortar Smooth", .55), ("Brick Width", slabs[0]), ("Row Height", slabs[1]), ("Bias", 0.0)):
            bt.inputs[k].default_value = v
        n.set(bt.inputs["Color1"], (.62, .62, .62))
        n.set(bt.inputs["Color2"], (1.3, 1.26, 1.2))
        n.set(bt.inputs["Mortar"], (.1, .09, .08))
        col = n.mix(1.0, col, bt.outputs["Color"], "MULTIPLY")
        joint = bt.outputs["Fac"]
        # Here and there a stone has cracked right through.
        vor = n.new("ShaderNodeTexVoronoi", feature="DISTANCE_TO_EDGE")
        n.link(n.scale(warp.outputs[0], (.9, .9, .9)), vor.inputs["Vector"])
        crack = n.math("MULTIPLY", n.ramp(vor.outputs["Distance"], .0, .006, 1.0, 0.0), n.ramp(n.noise(p, .55, 3, .6), .63, .66))
        joint = n.math("MAXIMUM", joint, n.math("MULTIPLY", crack, .7))
        # Grit and moss sit in the joints.
        fill = n.mix(n.ramp(n.noise(p, .9, 4, .65), .47, .6), (.045, .04, .034), (.05, .062, .02))
        col = n.mix(n.math("MULTIPLY", joint, .85), col, fill)
    # Puddles fill the low spots of the scan first.
    pools = n.noise(p, .34, 4, .55)
    if slabs:  # many small ones, a hand to a metre wide, in the hollows between the stones
        pools = n.math("ADD", n.math("MULTIPLY", pools, .5), n.math("MULTIPLY", n.noise(p, 1.5, 4, .55), .5))
    low = n.math("SUBTRACT", pools, n.math("MULTIPLY", lum(n, col), .22))
    puddle = n.ramp(low, (.535 if slabs else .53) - .14 * wet, (.575 if slabs else .575) - .14 * wet)
    if mix:  # trodden sand drinks most of it: only the deepest hollows still stand wet
        puddle = n.ramp(low, .575 - .14 * wet, .62 - .14 * wet)
    damp = n.ramp(low, .36 - .2 * wet, .52 - .14 * wet)
    col = n.mix(n.math("MULTIPLY", damp, dark), col, (.3, .28, .25), "MULTIPLY")
    rough = n.math("ADD", n.math("MULTIPLY", n.math("MULTIPLY", r, n.math("SUBTRACT", 1.0, n.math("MULTIPLY", damp, .62))),
                                 n.math("SUBTRACT", 1.0, puddle)), .05 if slabs else .035)
    b = n.new("ShaderNodeBump")
    b.inputs["Distance"].default_value = .012
    n.link(n.math("MULTIPLY", n.math("SUBTRACT", 1.0, n.math("MULTIPLY", puddle, .96)), .75), b.inputs["Strength"])
    n.link(lum(n, col), b.inputs["Height"])
    if slabs:
        rough = n.math("ADD", n.math("MULTIPLY", rough, .42), .03)  # rain has just stopped: a film of water lies on everything
        col = n.mix(1.0, col, (.42, .41, .36), "MULTIPLY")
        cell = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")  # each stone lies a degree or two off level, so a lamp's streak jumps from one to the next
        n.link(bt.outputs["Color"], cell.inputs["Vector"])
        off = n.new("ShaderNodeVectorMath", operation="MULTIPLY_ADD")
        n.link(cell.outputs["Color"], off.inputs[0])
        off.inputs[1].default_value, off.inputs[2].default_value = (.05, .05, 0), (-.025, -.025, 0)
        lie = n.new("ShaderNodeVectorMath", operation="ADD")
        n.link(g.outputs["Normal"], lie.inputs[0])
        n.link(off.outputs[0], lie.inputs[1])
        even = n.new("ShaderNodeVectorMath", operation="NORMALIZE")
        n.link(lie.outputs[0], even.inputs[0])
        ripple = n.bump(n.noise(p, 16, 5, .7), n.math("ADD", .1, n.math("MULTIPLY", n.math("SUBTRACT", 1.0, puddle), .4)), .02, even.outputs[0])  # the film of water is never quite flat
        b.inputs["Distance"].default_value = .035
        n.link(n.math("SUBTRACT", 1.0, n.math("MULTIPLY", puddle, .62)), b.inputs["Strength"])
        n.link(ripple, b.inputs["Normal"])
        edge = n.bump(n.math("SUBTRACT", 1.0, joint), 1.0, .035, b.outputs[0])
        n.bsdf(col, rough, normal=edge, spec=.6)
        return
    n.bsdf(col, rough, normal=b.outputs[0], spec=.55)


def road(name, sid, second, fresh, tile=2.0, mean=ROAD_MEAN, paint=0.0, wet=.5):
    """The roadway, and the paint on it (paint 1): coarse bitumen, older cracked stretches, mended squares and trenches with a bead of tar, wandering
    and netted cracks, wheel ruts with oil between, a gritty gutter, damp and a little standing water. By the place in the world, so everything on a
    street agrees; `wide` on the strip is its width. Unreal has the same sums in DistrictArtRoadCode."""
    n = Nodes(name)
    g = n.new("ShaderNodeNewGeometry")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(g.outputs["Position"], s.inputs[0])
    x, y = X(n, s.outputs[0]), X(n, s.outputs[1])

    def vec(a, b, c=0.0):
        v = n.new("ShaderNodeCombineXYZ")
        for i, k in enumerate((a, b, c)):
            n.link(k.s, v.inputs[i]) if isinstance(k, X) else setattr(v.inputs[i], "default_value", k)
        return v.outputs[0]

    def rough_(scale, slip, detail=3.0):
        return X(n, n.noise(vec(x * scale, y * scale, slip), 1.0, detail, .5))

    def dice(a, b, c):
        w = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")
        n.link(vec(a, b, c), w.inputs["Vector"])
        return X(n, w.outputs["Value"])

    def picture(kind, at, data=False):
        return n.image(os.path.join(SCANS, kind[0], kind[1] + ".jpg"), at, data, box=False)

    grey = lambda c: X(n, lum(n, c))
    ax, ay = x / tile, y / tile
    one, other = vec(ax, ay), vec(ax * .829 - ay * .559 + .37, ax * .559 + ay * .829 + .37)
    take = rough_(.31, .5).step(.44, .56)
    grit = take.mix(grey(picture((sid, "diff"), one)), grey(picture((sid, "diff"), other)))
    r = take.mix(grey(picture((sid, "rough"), one, True)), grey(picture((sid, "rough"), other, True)))
    grain = grit / mean
    c = n.mix(1.0, (.078, .078, .081), ((1.0 + (grain - 1.0) * 1.9).max(.12).min(3.2) * (.78 + .44 * rough_(.17, 3.0))).s, "MULTIPLY")
    age = dice((x / 31.0).floor(), (y / 27.0).floor(), 2.0)
    older = (age > .62) * rough_(.12, 9.0).step(.36, .5)
    att = n.new("ShaderNodeAttribute", attribute_name="across", attribute_type="GEOMETRY")
    wide = X(n, n.new("ShaderNodeAttribute", attribute_name="wide", attribute_type="GEOMETRY").outputs["Fac"])
    across, on = X(n, att.outputs["Fac"]), (wide > 5.0) * (0.0 if paint else 1.0)
    lane = ((across.abs() / 3.5).fract() - .5) * 3.5
    bell = lambda v, w: X(n, n.math("EXPONENT", ((v / w) * (v / w) * -1.0).s))
    rut = on * bell(lane.abs() - .8, .34) * (.6 + .8 * rough_(.4, 6.0))
    oil = on * bell(lane, .33) * rough_(1.9, 8.0).step(.42, .66)
    bead, cut, lift, fills = X(n, n.math("ADD", 0.0, 0.0)), X(n, n.math("ADD", 0.0, 0.0)), X(n, n.math("ADD", 0.0, 0.0)), []
    wob = .05 * (rough_(3.0, 4.0) - .5)
    for k, (cw, ch) in enumerate(((9.0, 6.4), (43.0, 37.0))):
        u, v = x / cw + .43 * k, y / ch + .43 * k
        i, j = u.floor(), v.floor()
        h = [dice(i, j, 21.0 + k + q) for q in (0, 5, 9, 13, 17, 23)]
        if k == 0:
            use = h[0] < .26
            sx, sy = .45 + 1.9 * h[1], .4 + 1.3 * h[2]
            mx, my = (h[3] - .5) * (cw - .4 - 2.0 * sx).max(0.0), (h[4] - .5) * (ch - .4 - 2.0 * sy).max(0.0)
        else:
            use, tall = h[0] < .75, h[0] > .37
            sx, sy, mx, my = tall.mix(21.4 * (tall * 0.0 + 1.0), .42 * (tall * 0.0 + 1.0)), tall.mix(.42 * (tall * 0.0 + 1.0), 18.4 * (tall * 0.0 + 1.0)), 0.0, 0.0
        d = (((u.fract() - .5) * cw - mx).abs() - sx).max(((v.fract() - .5) * ch - my).abs() - sy) + wob
        mend = (1.0 - d.step(-.012, .02)) * use
        fills.append((mend, h[5], k))
        older, cut = older * (1.0 - mend), cut.max(mend)
        lift = lift + mend * (h[5] - .4) * .012
        bead = bead.max((1.0 - d.abs().step(.018, .036)) * rough_(.8, 5.0).step(.3, .42) * use)
    c = n.mix((older * .85).s, c, n.mix(1.0, (.95, .94, .9), lum(n, picture((second, "diff"), vec(y / 3.0 + age, x / 3.0 + age))), "MULTIPLY"))
    c = n.mix(1.0, c, ((1.0 - .24 * rut) * (1.0 - .55 * oil)).s, "MULTIPLY")
    r = (rut * .5).mix(r, .52)
    r = (oil * .6).mix(r, .34)
    tar = grey(picture((fresh, "diff"), vec(x / 1.7, y / 1.7)))
    for mend, new, k in fills:
        c = n.mix((mend * .92).s, c, n.mix(1.0, (1.0, 1.0, 1.03), (tar * new.mix(ROAD_TAR[0], ROAD_TAR[1])).s, "MULTIPLY"))
        r = (mend * .6).mix(r, .86)
    # Long cracks along the level lines of a slow noise: how far to one = the noise's own height over its steepness.
    qx, qy = x + (rough_(1.3, 1.0) - .5) * .9, y + (rough_(1.3, 2.0) - .5) * .9
    level = lambda a, b: X(n, n.noise(vec(a * .33, b * .33, 7.0), 1.0, 0.0, .5))
    n0 = level(qx, qy)
    dx_, dy_ = (level(qx + .06, qy) - n0) / .06, (level(qx, qy + .06) - n0) / .06
    far = (n0 - .5).abs() / (dx_ * dx_ + dy_ * dy_).pow(.5).max(.03)
    where = rough_(.19, 5.0).step(.44, .5) * (1.0 - cut)
    sealed = X(n, n.noise(vec(x * .05, y * .05, 2.0), 1.0, 0.0)) > .56
    long_ = (1.0 - (far + .012 * (rough_(9.0, 3.0) - .35)).step(.003, .011)) * where
    bead = bead.max((1.0 - (far + .03 * (rough_(4.0, 3.0) - .5)).step(.028, .05)) * where * sealed)
    tired = (rough_(.27, 15.0) + .05 * rut).step(.55, .64) * (1.0 - cut)
    vor = n.new("ShaderNodeTexVoronoi", feature="DISTANCE_TO_EDGE")
    n.link(vec((x + (rough_(1.3, 1.0) - .5) * .16) / .21, (y + (rough_(1.3, 2.0) - .5) * .16) / .21), vor.inputs["Vector"])
    vor.inputs["Scale"].default_value = 1.0
    spread = rough_(5.0, 17.0)
    net = X(n, vor.outputs["Distance"]) - .05 * spread
    crack = (long_ * (1.0 - bead)).max((1.0 - net.step(-.012, .014)) * spread.step(.3, .42) * tired)
    edge = on * (1.0 - (wide * .5 - across.abs() + .6 * (rough_(.9, 9.0) - .5)).step(.05, .95))
    c = n.mix((edge * .6).s, c, n.mix(1.0, (.085, .074, .058), (.5 + .9 * grain).s, "MULTIPLY"))
    if paint:
        hold = rough_(1.1, 12.0) * .62 + rough_(7.0, 13.0) * .38 + .12 * (1.0 - grain)
        us = n.new("ShaderNodeSeparateXYZ")
        n.link(n.new("ShaderNodeUVMap").outputs[0], us.inputs[0])
        rim = X(n, us.outputs[0]).min(X(n, us.outputs[1])) - .03 * rough_(14.0, 16.0)
        keep = rim.step(0.0, .008) * (hold - .05 * (1.0 - rim / .06).sat()).step(.41, .47) * (1.0 - crack) * (1.0 - .7 * rough_(.45, 14.0).step(.62, .7))
        c = n.mix(keep.s, c, n.mix(1.0, (.5, .49, .45), ((.72 + .3 * rough_(2.4, 15.0)) * (grain * .5).sat().mix(.82, 1.08)).s, "MULTIPLY"))
        r = (keep * .7).mix(r, .62)
        lift, bead = lift + keep * .001, bead * (1.0 - keep)
    c = n.mix((bead * .92).s, c, (.011, .011, .012))
    r = (bead * .85).mix(r, .33)
    c = n.mix((crack * .85).s, c, (0, 0, 0))
    r = crack.mix(r, .95)
    lift = lift + bead * .004 - crack * .008
    low = rough_(.23, 40.0) * .7 + rough_(.9, 44.0) * .3 + .05 * rut + .1 * edge - .05 * (grain - 1.0) - lift * 4.0
    damp, pool = low.step(.62 - .3 * wet, .74 - .3 * wet), low.step(.735 - .13 * wet, .75 - .13 * wet)
    c = n.mix(1.0, c, ((1.0 - .5 * damp) * (1.0 - .38 * pool)).s, "MULTIPLY")
    r = r * (1.0 - .32 * damp)
    r = pool.mix(r, .05)
    b = n.new("ShaderNodeBump")
    b.inputs["Distance"].default_value = 1.0
    n.link((1.0 - pool).s, b.inputs["Strength"])
    n.link((lift + grain * .0022 * (1.0 - .45 * rut)).s, b.inputs["Height"])
    n.bsdf(c, r.sat().s, normal=b.outputs[0], spec=.5)


def cloth(name, palette, translucent=.25, rough=.8, tarp=False, stripes=True):
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    p = n.pos()
    weave, _ = n.scan("rough_linen" if not tarp else "hessian_230", .5 if not tarp else .34, p, rough=False)
    col = n.palette(palette)
    vc = n.new("ShaderNodeVertexColor", layer_name="Col")
    col = n.mix(1.0, col, vc.outputs[0], "MULTIPLY")
    if tarp:
        # Sewn together from what was at hand: straight pieces, a third of them in another colour.
        sheet = n.scale(uv.outputs[0], (3.24, 3.2, 1))  # metres on the sheet
        warp = n.new("ShaderNodeVectorMath", operation="ADD")
        n.link(sheet, warp.inputs[0])
        n.link(n.wobble(sheet, 1.7, .03), warp.inputs[1])
        at = n.new("ShaderNodeSeparateXYZ")
        n.link(warp.outputs[0], at.inputs[0])
        cut = [n.math("ADD", n.math("DIVIDE", at.outputs[k], size), n.math("ADD", n.attr("seed"), .31 - .14 * k)) for k, size in enumerate((1.08, 1.4))]
        which = n.new("ShaderNodeCombineXYZ")
        for k in (0, 1):
            n.link(n.math("FLOOR", cut[k]), which.inputs[k])
        n.link(n.math("FLOOR", n.math("MULTIPLY", n.attr("seed"), 97.0)), which.inputs[2])
        toss = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")
        n.link(which.outputs[0], toss.inputs["Vector"])
        sep = n.new("ShaderNodeSeparateColor")
        n.link(toss.outputs["Color"], sep.inputs[0])
        other = n.mix(n.math("GREATER_THAN", sep.outputs[1], .5), n.mix(n.math("GREATER_THAN", sep.outputs[2], .5), (.05, .13, .32), (.55, .34, .07)), n.mix(n.math("GREATER_THAN", sep.outputs[2], .5), (.4, .06, .04), (.2, .2, .19)))
        col = n.mix(n.math("MULTIPLY", n.math("GREATER_THAN", sep.outputs[0], .66), .8), col, other)
        rims = [n.math("MULTIPLY", n.math("SUBTRACT", .5, n.math("ABSOLUTE", n.math("SUBTRACT", n.math("FRACT", cut[k]), .5))), size) for k, size in enumerate((1.08, 1.4))]
        seam = n.ramp(n.math("MINIMUM", *rims), .004, .014, 1.0, 0.0)
    elif stripes:
        stripe = n.new("ShaderNodeTexWave", bands_direction="Y")
        n.link(n.scale(uv.outputs[0], (1, 5.5, 1)), stripe.inputs["Vector"])
        has = n.math("GREATER_THAN", n.math("FRACT", n.math("MULTIPLY", n.attr("seed"), 7.7)), .66)
        col = n.mix(n.math("MULTIPLY", has, n.ramp(stripe.outputs["Fac"], .7, .78, 0, .7)), col, (.5, .42, .3))
    col = n.mix(.75, col, n.mix(1.0, weave, (1.7, 1.75, 1.8), "MULTIPLY"), "MULTIPLY")
    stain = n.ramp(n.noise(p, 2.4, 6, .68), .42, .72)
    col = n.mix(n.math("MULTIPLY", stain, .75 if tarp else .35), col, (.2, .15, .1), "MULTIPLY")
    col = n.hue(col, .015, .2)
    if tarp:
        # A sheet that has been folded, patched and hung in the rain for years: seams, fold lines, a stitched hem with eyelets.
        fold = n.math("MAXIMUM", *(n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", n.math("FRACT", n.math("DIVIDE", at.outputs[k], .54)), .5)), .0, .03, 1.0, 0.0) for k in (0, 1)))
        crease = n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", n.noise(warp.outputs[0], 3.4, 2, .5), .5)), .0, .05, 1.0, 0.0)
        side = n.new("ShaderNodeSeparateXYZ")
        n.link(sheet, side.inputs[0])
        rim = n.math("MINIMUM", n.math("MINIMUM", side.outputs[0], n.math("SUBTRACT", 3.24, side.outputs[0])), n.math("MINIMUM", side.outputs[1], n.math("SUBTRACT", 3.2, side.outputs[1])))
        hem = n.ramp(rim, .055, .06, 1.0, 0.0)
        along = n.math("SUBTRACT", n.math("FRACT", n.math("DIVIDE", side.outputs[0], .27)), .5)
        ring = n.math("SQRT", n.math("ADD", n.math("POWER", n.math("MULTIPLY", along, .27), 2), n.math("POWER", n.math("SUBTRACT", side.outputs[1], .03), 2)))
        eyelet, hole = n.ramp(ring, .014, .016, 1.0, 0.0), n.ramp(ring, .007, .009, 1.0, 0.0)
        stitch = n.math("MULTIPLY", n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", rim, .05)), .002, .004, 1.0, 0.0), n.math("GREATER_THAN", n.math("FRACT", n.math("MULTIPLY", n.math("ADD", side.outputs[0], side.outputs[1]), 45.0)), .4))
        col = n.mix(n.math("MULTIPLY", n.math("MAXIMUM", fold, n.math("MULTIPLY", crease, .25)), n.math("MULTIPLY", n.ramp(n.noise(p, 5.0, 4, .7), .44, .62), .32)), col, (.5, .46, .4))  # the colour has cracked off along the folds
        col = n.mix(n.math("MULTIPLY", seam, .7), col, (.04, .035, .03))
        mould = n.math("MULTIPLY", n.ramp(n.noise(p, 26.0, 3, .7), .6, .68), n.ramp(n.noise(p, 1.6, 3), .45, .62))
        col = n.mix(n.math("MULTIPLY", mould, .75), col, (.03, .032, .02))
        col = n.mix(n.math("MULTIPLY", hem, .45), col, (.1, .085, .065))
        col = n.mix(n.math("MULTIPLY", stitch, .8), col, (.6, .55, .45))
        col = n.mix(hole, n.mix(eyelet, col, (.42, .3, .13)), (.01, .01, .01))
    wr = n.ramp(n.noise(p, 3.0, 4), .4, .65, .22, .55) if tarp else rough
    nm = n.bump(lum(n, weave), .5, .004)
    if tarp:
        nm = n.bump(n.noise(p, 7.0, 5, .6), .35, .02, nm)
        nm = n.bump(n.math("ADD", n.math("MULTIPLY", crease, .5), fold), .7, .012, nm)
        nm = n.bump(n.math("ADD", n.math("ADD", hem, eyelet), seam), .8, .006, nm)
    s = n.bsdf(col, wr, normal=nm, spec=.5 if tarp else .2, finish=False)
    tr = n.new("ShaderNodeBsdfTranslucent")
    n.set(tr.inputs["Color"], n.mix(1.0, col, (1.6, 1.35, 1.1), "MULTIPLY"))
    mx = n.new("ShaderNodeMixShader")
    mx.inputs[0].default_value = translucent
    n.link(s, mx.inputs[1])
    n.link(tr.outputs[0], mx.inputs[2])
    n.link(mx.outputs[0], n.out.inputs[0])


def lit_window(name, strength, kit_pane=False):
    """A room behind the glass, worked out per pixel from where one looks through it (no model, no picture): walls, floor and
    ceiling, a lamp with its pool of light, cupboard and pictures, then curtains or a slatted blind just behind the pane.
    UVs are metres: sideways from the middle of the room, up from its floor. Unreal has the same sums in DistrictArtGlowCode."""
    n = Nodes(name)
    s = n.new("ShaderNodeSeparateXYZ")
    if kit_pane:  # shop row panes have no metric UVs: use the piece's own axes
        tc = n.new("ShaderNodeTexCoord")
        sw = n.new("ShaderNodeSeparateXYZ")
        n.link(tc.outputs["Object"], sw.inputs[0])
        u, v = X(n, sw.outputs[0]), X(n, sw.outputs[2])
        u, v = ((u / 3.0 + .5).fract() - .5) * 3.0, (v / 2.7).fract() * 2.7
    else:
        uv = n.new("ShaderNodeUVMap")
        n.link(uv.outputs[0], s.inputs[0])
        u, v = X(n, s.outputs[0]), X(n, s.outputs[1])
    seed, lit = X(n, n.attr("seed")), X(n, n.attr("lit"))
    if not kit_pane:  # a big piece with many windows: room k has its UVs 8 k metres to the side, its own look and its own lamp
        k = ((u + 4.0) / 8.0).floor()
        u = u - k * 8.0
        many = k > .5
        seed = (seed + k * .381966).fract()
        lit = many.mix(lit, lit * ((seed * 23.3).fract() < .25) * (.35 + .4 * (seed * 57.1).fract()))
    h = [(seed * k + .13).fract() for k in (9.1, 5.3, 17.7, 31.3, 47.9, 71.7)]
    # The look, in the room's own frame: right, up, in.
    g = n.new("ShaderNodeNewGeometry")
    right = n.new("ShaderNodeVectorMath", operation="CROSS_PRODUCT")
    right.inputs[0].default_value = (0, 0, 1)
    n.link(g.outputs["True Normal"], right.inputs[1])

    def along(a):
        d = n.new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
        n.link(g.outputs["Incoming"], d.inputs[0])
        n.link(a, d.inputs[1]) if not isinstance(a, tuple) else setattr(d.inputs[1], "default_value", a)
        return X(n, d.outputs["Value"])
    dx, dz, dw = along(right.outputs[0]) * -1.0 + 1e-5, along((0, 0, 1)) * -1.0 + 1e-5, along(g.outputs["True Normal"]).abs() + .02
    W, H, D = 1.75, 2.72, 2.3 + 1.4 * h[1]
    tx = ((dx > 0.0) * 2.0 * W - W - u) / dx
    tz = ((dz > 0.0) * H - v) / dz
    tw = D / dw
    t = tx.min(tz).min(tw)
    x, y, w = u + dx * t, v + dz * t, dw * t
    back, side = (tw < tx) * (tw < tz), (tx < tz) * (tx < tw)
    up = (1.0 - back - side).sat() * (dz > 0.0)
    down = (1.0 - back - side).sat() * (dz < 0.0)
    lx, ly, lw = (h[0] - .5) * 1.7, 2.12, 1.15 + .5 * h[2]
    d2 = (x - lx) * (x - lx) + (y - ly) * (y - ly) + (w - lw) * (w - lw)
    light = .035 + X(n, n.math("DIVIDE", .85, (.32 + d2 * 1.5).s))
    # Surfaces: papered or painted walls over a darker dado, boards, ceiling; cupboard, picture, shelves of things.
    wall = .52 + .1 * (x * 21.0).sin() * (h[3] > .6) - .24 * (y < 1.0) - .1 * (y < 1.04) * (y > .98)
    box = back * ((x - (h[4] - .5) * 2.0).abs() < .52) * (y < 1.12 + h[5] * .83)
    slats = (1.0 - ((y * 3.1).fract() - .06 < 0.0) * .7) * (.35 + .65 * ((x * 5.3).floor() * 12.9 + (y * 3.1).floor() * 78.2 + seed * 40.0).sin().abs())
    pic = back * ((x + ((h[4] < .5) * 2.0 - 1.0) * (.47 + .7 * h[2])).abs() < .27) * ((y - 1.62).abs() < .2)
    shade_ = back * wall + side * wall * .85 + up * .7 + down * (.2 + .07 * ((x * 9.0).fract() < .08))
    # A door on the side the cupboard leaves free: its frame, then the leaf or, in one room of three, the dark passage behind it.
    off = (x - ((h[4] < .5) * 2.0 - 1.0) * (.35 + .45 * h[1])).abs()
    door = back * (off < .5) * (y < 2.12)
    shade_ = door.mix(shade_, ((off > .42) + (y > 2.04)).min(1.0).mix(.05 + .24 * (h[3] > .33), .92))
    shade_ = (box * .92).mix(shade_, slats * .22)
    mount = ((x + ((h[4] < .5) * 2.0 - 1.0) * (.47 + .7 * h[2])).abs() > .19) + ((y - 1.62).abs() > .12)
    shade_ = pic.mix(shade_, mount.min(1.0).mix(.1, .95))
    corner = (1.0 - back * (1.0 - ((x.abs() - W).abs() / .35).sat()) * .35) * (1.0 - side * (1.0 - ((D - w) / .35).sat()) * .35)
    room = shade_ * light * corner
    # The lamp itself: how near the look passes it, if nothing stands before it.
    to = (lx - u) * dx + (ly - v) * dz + lw * dw
    px, py, pw = u + dx * to - lx, v + dz * to - ly, dw * to - lw
    near = (px * px + py * py + pw * pw).pow(.5)
    lamp = (1.0 - near.step(.085, .11)) * 2.2 + X(n, n.math("DIVIDE", .008, (.02 + near * near).s))
    room = room + lamp
    # Curtains hang a hand behind the pane, parted by chance; a blind instead in one room of four.
    cu, cv_ = u + dx * X(n, n.math("DIVIDE", .12, dw.s)), v
    gap = .24 + 1.05 * h[2] * (h[5] > .16)  # never quite shut: a room shows through every pane
    sway = .035 * (v * 3.1 + seed * 30.0).sin() + .1 * (1.0 - (v - 1.1).abs()).sat() * h[4]
    away = (cu - (h[4] - .5) * .9).abs() - gap + sway
    cloth = away.step(0.0, .03)
    folds = ((cu * 44.0 + (cu * 7.0 + seed * 20.0).sin() * 2.2).sin() * .5 + .5).pow(1.4)
    through = X(n, n.math("DIVIDE", .75, (.55 + (cu - lx) * (cu - lx) * .7 + (v - ly) * (v - ly) * .55).s)) * (.3 + .55 * folds) * (.45 + .5 * h[3])
    blind = (h[0] > .76)
    slat = (v * 17.0).fract()
    drop = (v > 1.3 + .75 * h[4])
    slits = (1.0 - (slat - .5).abs() * 2.0).sat().pow(3.0)
    blinds = drop.mix(room, slits * room * .85 + .1 * light + .03)
    out = blind.mix(cloth.mix(room, through), blinds)
    # Hues: lamp colour by room; the cloth has its own.
    pick = lambda f, a, b: n.mix(f.s, a, b)
    warm = pick(h[1].step(.35, .75), (1, .5, .2), (1, .72, .42))
    warm = pick(h[3] > .93, warm, (.8, .9, .8))          # a cold tube
    dyes = n.palette_at(h[4].s, [(.95, .42, .16), (.86, .24, .1), (.95, .66, .36), (.5, .56, .28), (.35, .52, .6), (.9, .5, .4)])
    paint = n.palette_at(h[5].s, [(1, .92, .78), (.86, .92, .74), (1, .78, .66), (.9, .86, .84), (1, .9, .62)])
    col = pick((cloth * (1.0 - blind)), n.mix(1.0, warm, paint, "MULTIPLY"), n.mix(.75, warm, dyes, "MULTIPLY"))
    dirty = X(n, n.ramp(n.noise(n.pos(), 5.0, 5), .35, .72, 1.0, .62))
    level_ = (.55 + .6 * h[3]) * strength
    # Unlit, which is most of them and all of them by day: the same room as plain surfaces, darker the deeper it lies, so that
    # whatever light the street has falls on curtains, sashes and the sill of the room. No glow at all.
    deep = X(n, n.math("DIVIDE", 1.25, (1.0 + w * w * .42).s)) * corner * (shade_ + down * .3 * (1.0 - w / 1.7).sat())
    deep = (1.0 - near.step(.13, .15)).mix(deep, .62)  # the lamp's shade, seen by day
    inside = n.mix(1.0, paint, (deep * 1.0).s, "MULTIPLY")
    drape = n.mix(1.0, n.mix(.55, (.8, .76, .68), dyes), (.08 + .26 * folds).s, "MULTIPLY")
    slat_ = n.mix(1.0, (.62, .58, .5), (.1 + .3 * (1.0 - slits)).s, "MULTIPLY")
    base = pick(blind * drop, pick(cloth * (1.0 - blind), inside, drape), slat_)
    # Dust and rain marks on the pane, thicker towards its foot.
    film = X(n, n.ramp(n.noise(n.pos(), 1.0, 5, .65, (7.0, 7.0, .8)), .42, .75)) * (.3 + .7 * (1.0 - v / 2.4).sat())
    base = pick(film * .22, base, (.17, .16, .14))
    glass = n.bsdf(base, (.05 + film * .3).s, normal=n.bump(n.noise(n.pos(), 3.2, 2), .05, .02), emit=col, strength=(out * dirty * level_ * lit.max(.0)).s, spec=.75)
    n.mat.cycles.emission_sampling = "NONE"
    return glass


def office_window(name, strength):
    """Offices behind a tower's glass, worked out per pixel: whole floors or parts of them burn, each with its own light; ceiling lamps in rows,
    columns, desks with screens, partitions, a core wall with doors, somebody standing about, blinds. UVs are metres from the panel's middle and
    foot, a storey each 4 m. Unreal has the same sums in DistrictArtGlowCode."""
    n = Nodes(name)
    uv, sw = n.new("ShaderNodeUVMap"), n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], sw.inputs[0])
    u, v = X(n, sw.outputs[0]), X(n, sw.outputs[1])
    g = n.new("ShaderNodeNewGeometry")
    right = n.new("ShaderNodeVectorMath", operation="CROSS_PRODUCT")
    right.inputs[0].default_value = (0, 0, 1)
    n.link(g.outputs["True Normal"], right.inputs[1])
    ps = n.new("ShaderNodeSeparateXYZ")
    n.link(g.outputs["Position"], ps.inputs[0])

    def dot(a, b):
        d = n.new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
        n.link(a, d.inputs[0])
        n.link(b, d.inputs[1]) if not isinstance(b, tuple) else setattr(d.inputs[1], "default_value", b)
        return X(n, d.outputs["Value"])

    def dice(*k):
        c = n.new("ShaderNodeCombineXYZ")
        for i, a in enumerate(k):
            n.link(a.s, c.inputs[i]) if isinstance(a, X) else setattr(c.inputs[i], "default_value", a)
        w = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")
        n.link(c.outputs[0], w.inputs["Vector"])
        return X(n, w.outputs["Value"])
    look = g.outputs["Incoming"]
    dx, dz, dw = dot(look, right.outputs[0]) * -1.0 + 1e-5, dot(look, (0, 0, 1)) * -1.0 + 1e-5, dot(look, g.outputs["True Normal"]).abs() + .03
    y0 = v - (v / 4.0).floor() * 4.0
    storey = ((X(n, ps.outputs[2]) - y0) / 4.0 + .63).floor()
    fs = n.new("ShaderNodeSeparateXYZ")
    n.link(g.outputs["True Normal"], fs.inputs[0])
    turn = X(n, n.math("ARCTAN2", fs.outputs[1], fs.outputs[0]))
    turn = (turn * 12.7324 + .5).floor() / 12.7324   # no pane hangs quite straight: its direction is rounded, or far from the middle rooms would not join
    x0 = X(n, ps.outputs[1]) * X(n, n.math("COSINE", turn.s)) - X(n, ps.outputs[0]) * turn.sin()
    slip = x0 - u
    tone = X(n, n.attr("tone"))
    house = (tone * 199.0).floor() + .5
    h1, h2, h3 = dice(storey, house, 1.0), dice(storey, house, 2.0), dice(storey, house, 3.0)
    deep = 5.5 + 5.0 * h2
    tz, tw = ((dz > 0.0) * 3.15 - y0) / dz, deep / dw
    t0 = tz.min(tw)
    wall_at = (((u + 3.0) / 6.0).floor() + (dx > 0.0)) * 6.0 - 3.0
    ts = (wall_at - u) / dx
    field = ((slip + 6.0 * ((u + 3.0) / 6.0).floor()) / 6.0 + .137).floor()
    post_ = field + (dx > 0.0)
    part = (ts < t0) * ((dice(post_, storey, 4.0) < .25) + ((post_ * .5).fract() < .25)).min(1.0)
    t = part.mix(t0, ts)
    x, y, w = u + dx * t, y0 + dz * t, dw * t
    hz = dice((field * .5).floor(), storey, house)
    burn = (h1 < .26).mix((hz < .24) * (.55 + .5 * h3), .75 + .35 * hz)
    hk = dice((field * .5).floor(), storey, house + 3.0)   # what the room is for: desks, a long table, racks of machines, a lounge
    table, racks, lounge = (hk > .46) * (hk < .64), (hk > .64) * (hk < .76), hk > .76
    desks = (1.0 - table - racks - lounge).sat()
    up, down = (1.0 - part) * (tz < tw) * (dz > 0.0), (1.0 - part) * (tz < tw) * (dz < 0.0)
    back = (1.0 - part - up - down).sat()
    own = n.palette_at(h3.s, [(.9, .88, .84), (.35, .5, .62), (.72, .3, .2), (.86, .68, .4), (.4, .52, .42), (.8, .8, .86)])
    wide = h2 < .5
    cx, cz = (x + .75) / wide.mix(3.0, 1.5), (w + .3) / wide.mix(1.5, 2.4)
    lamp = ((cx.fract() - .5).abs() < wide.mix(.31, .08)) * ((cz.fract() - .5).abs() < wide.mix(.05, .37)) * (dice(cx.floor(), cz.floor(), storey) > .09)
    seam = ((x / .6).fract().min((w / .6).fract())) < .04
    bay, bx = ((x + slip) / 3.0).floor(), ((x + slip) / 3.0).fract() * 3.0
    hb = dice(bay, storey, 7.0)
    off = (bx - 1.5).abs()
    wall = X(n, n.math("ADD", .38, 0.0))
    shelf = (.12 + .5 * dice((bx / .13).floor(), (y / .35).floor(), hb * 50.0)) * (1.0 - ((y / .35).fract() < .1) * .8)
    wall = ((hb > .3) * (hb < .52) * (off < 1.1) * (y < 2.1)).mix(wall, shelf)
    wall = ((hb < .3) * (off < .55) * (y < 2.2)).mix(wall, (off > .49).mix(.16, .8))
    wall = racks.mix(wall, .05 + .05 * ((y / .3).fract() > .12))
    board = back * (1.0 - racks) * (hb > .86) * (off < 1.0) * ((y - 1.6).abs() < .55)
    pool = ((x / 1.5 * 6.2832 + 1.5708).sin() * .5 + .5) * ((w / 2.4 * 6.2832 + 1.5708).sin() * .5 + .5)
    fall = lambda run, corner: (.45 + .8 * y.step(0.0, 2.1)) * (1.0 - .6 * y.step(2.3, 3.15)) * (.72 + .4 * (run * 6.2832 + 1.5708).sin()) * (.6 + .4 * corner)
    skin = part * ((y < 1.0).mix(.4, .26) * (1.0 - .5 * ((w / 1.2).fract() < .05))) * fall(w / 2.4, w.min(deep - w).step(0.0, .7)) + up * (.24 - .08 * seam)
    skin = skin + down * (.1 + .04 * ((((x / .6).floor() + (w / .6).floor()) * .5).fract() > .4)) * (.5 + 1.1 * pool) + back * wall * board.mix(fall((x + slip) / 1.5, pool * 0.0 + 1.0), 1.0)
    glow = up * lamp * (desks * 3.4 + table * 1.2 + racks * .25 + lounge * .5) + board * .9
    col = n.mix((part * .6 + back).s, (1, 1, 1), own)
    col = n.mix(board.s, col, (.35, .75, 1.0))
    dim = 1.0 / (1.0 + .02 * w * w)
    for k in (1, 0):
        d = 1.7 + 2.3 * k
        at = d / dw
        qx, qy = u + dx * at, y0 + dz * at
        c, fx = ((qx + slip) / 1.7).floor(), ((qx + slip) / 1.7).fract() * 1.7 - .85
        hd = dice(c, storey, 9.0 + k)
        use = (at < t) * (h2 < .82) * (hd < .8) * desks
        desk = use * (qy < .76) * ((qy > .7) + (fx.abs() > .78) + (qy < .62) * ((fx - .4).abs() < .24)).min(1.0)
        skin, glow, col = desk.mix(skin, (qy > .7).mix(.2, .55)), glow * (1.0 - desk), n.mix(desk.s, col, (1, 1, 1))
        px, pz = (fx + .12).abs(), (qy - 1.06).abs()
        mon = use * (px < .32) * (pz < .19)
        skin, glow = mon.mix(skin, .05), mon.mix(glow, .7 * (px < .3) * (pz < .17) * (hd < .45))
        col = n.mix(mon.s, col, n.mix((hd < .2).s, (.8, .9, 1.0), (.5, .75, 1.0)))
        ex, ez = (fx - .42) / .25, (qy - .72) / .42
        chair = use * (hd > .55) * (hd < .72) * (ex * ex + ez * ez < 1.0)
        skin, glow, col = chair.mix(skin, .07), glow * (1.0 - chair), n.mix(chair.s, col, (1, 1, 1))

        def put(what, tone_, light, tint):
            return what.mix(skin, tone_), what.mix(glow, light), n.mix(what.s, col, tint)
        here = at < t
        mx, seat = ((qx + 3.0) / 6.0).fract() * 6.0 - 3.0, (qx / .75).fract() * .75 - .375
        if k:
            skin, glow, col = put(here * table * (mx.abs() < 2.1) * ((qy - 2.28).abs() < .035), .3, 3.2, (1, .86, .66))
        top = here * table * (mx.abs() < 2.2) * (((qy - .73).abs() < .035) + (qy < .7) * ((mx.abs() - 1.5).abs() < .08)).min(1.0)
        skin, glow, col = put(top, (qy > .7).mix(.08, .45), 0.0, (1, .72, .48))
        ex, ez = seat / .23, (qy - .72) / .36
        skin, glow, col = put(here * table * (mx.abs() < 2.0) * (hd < .75) * (ex * ex + ez * ez < 1.0), .06, 0.0, (1, 1, 1))
        rx = ((qx + slip) / 1.5).fract() * 1.5
        rack = here * racks * (rx < 1.25) * (qy < 2.15) * (qy > .05)
        ux, uy = rx / .05, qy / .09
        hl = dice(ux.floor(), uy.floor(), c + 31.0)
        skin, glow, col = put(rack, .05 + .07 * (uy.fract() > .2), 0.0, (.7, .85, 1))
        led = rack * (hl < .09) * (rx > .1) * (rx < 1.1) * (ux.fract() > .35) * (uy.fract() > .45)
        skin, glow, col = put(led, .1, 1.6, n.mix((hl > .055).s, (.25, 1, .6), n.mix((hl > .08).s, (.3, .6, 1), (1, .45, .12))))
        lx, hs_ = ((qx + slip) / 3.0).fract() * 3.0 - 1.5, dice(((qx + slip) / 3.0).floor(), storey, 41.0 + k)
        sofa = here * lounge * (hs_ < .55) * (qy < .82) * (lx.abs() < 1.0) * ((qy < .44) + (lx.abs() > .8) + (qy > .5)).min(1.0)
        skin, glow, col = put(sofa, (qy > .1).mix(.03, (qy > .44).mix(.2, .3)), 0.0, own)
        nv = n.new("ShaderNodeCombineXYZ")
        n.link(qx.s, nv.inputs[0]); n.link(qy.s, nv.inputs[1]); n.link(storey.s, nv.inputs[2])
        rag = X(n, n.noise(nv.outputs[0], 8.0, 1, .5))
        ex, ez = (lx - .2) / .55, (qy - 1.35) / .8
        crown, pot = ((ex * ex + ez * ez).pow(.5) + 1.4 * (rag - .5) < .85) * (qy > .5), ((lx - .2).abs() < .2) * (qy < .5)
        skin, glow, col = put(here * lounge * (hs_ > .62) * (crown + pot).min(1.0), (qy > .5).mix(.12, .06 + .2 * rag), 0.0, n.mix((qy > .5).s, (1, .9, .8), (.45, .8, .35)))
        ex, ez = lx + 1.2, qy - 1.75
        skin, glow, col = put(here * lounge * (hs_ < .4) * (ex * ex + ez * ez < .029), .4, 2.6, (1, .7, .4))
    at = 1.05 / dw
    qx, qy = u + dx * at, y0 + dz * at
    hp = dice(((qx + slip) / 5.0).floor(), storey, 12.0)
    fx = ((qx + slip) / 5.0).fract() * 5.0 - 1.0 - 3.0 * (hp * 37.0).fract()
    ex, ez, hh = fx / .24, (qy - 1.12) / .42, qy - 1.66
    body = ((ex * ex + ez * ez < 1.0) + (fx * fx + hh * hh < .0132) + ((fx.abs() - .09).abs() < .075) * (qy < .95) * (qy > 0.0)).min(1.0) * (hp < .2) * (at < t)
    skin, glow, col = body.mix(skin, .09 + .2 * (qy > 1.5)), glow * (1.0 - body), n.mix(body.s, col, n.mix((qy < 1.5).s, (1, .8, .65), own))
    at = .75 / dw
    qx = u + dx * at
    post = ((((qx + 3.0) / 6.0).fract() - .5).abs() - .5).abs() * 6.0
    col_ = (post < .28) * (at < t)
    skin, glow, col = col_.mix(skin, .5 * (1.0 - post * post / .09).sat().pow(.5) + .08), glow * (1.0 - col_), n.mix(col_.s, col, (1, 1, 1))
    hs = dice(((x0 + 60.0) / 1.5).floor(), storey, 14.0)
    slat = (y0 / .055).fract()
    shut = (hs < .2) * (1.0 - racks) * (y0 > 3.15 - 2.3 * (hs * 31.0).fract()) * (slat > .26)
    cover = (.3 + .7 * slat) * (.4 + .6 * y0 / 3.15)
    hue = n.palette_at(h3.s, [(.86, .94, 1), (.86, .94, 1), (.86, .94, 1), (1, .86, .66), (1, .86, .66), (1, .8, .55), (.55, 1, .86)])
    hue = n.mix(lounge.s, n.mix(racks.s, hue, (.6, .8, 1)), (1, .74, .46))
    coat = n.palette_at(tone.s, [(.72, .88, 1), (.7, 1, .93), (.92, .94, .96), (1, .82, .62)])
    seen = n.mix(1.0, col, (skin * dim * .36 + glow).s, "MULTIPLY")
    seen = n.mix((shut * .92).s, seen, n.mix(1.0, (.3, .27, .22), cover.s, "MULTIPLY"))
    seen = n.mix(1.0, n.mix(1.0, seen, hue, "MULTIPLY"), coat, "MULTIPLY")
    base = n.mix(shut.s, n.mix(1.0, col, skin.s, "MULTIPLY"), n.mix(1.0, (.4, .38, .34), cover.s, "MULTIPLY"))
    base = n.mix(1.0, n.mix(1.0, base, coat, "MULTIPLY"), (.34 / (1.0 + .16 * w * w * (1.0 - shut)) + .012).s, "MULTIPLY")
    film = X(n, n.ramp(n.noise(n.pos(), 1.0, 5, .65, (1.7, 1.7, .25)), .5, .8))
    glass = n.bsdf(base, (.04 + film * .1).s, emit=seen, strength=(burn * strength).s, spec=.9)
    n.mat.cycles.emission_sampling = "NONE"
    return glass


def leaf(name, dark=1.0, canopy=False):
    n = Nodes(name)
    vc = n.new("ShaderNodeVertexColor", layer_name="Col")
    tints = [(.055, .1, .02), (.035, .075, .025), (.085, .11, .025), (.06, .08, .03)]
    tints = [tuple(c * dark for c in t) for t in tints]
    col = n.mix(1.0, n.palette(tints) if not canopy else (.03, .05, .018), vc.outputs[0], "MULTIPLY")
    if canopy:
        t = n.new("ShaderNodeTexCoord")
        spots = n.noise(t.outputs["Object"], .5, 8, .8)
        col = n.mix(n.ramp(spots, .4, .65), n.mix(1.0, col, (.25, .25, .25), "MULTIPLY"), col)
        n.bsdf(col, .8, normal=n.bump(spots, 1.0, 4.0))
        return
    s = n.bsdf(col, .42, spec=.45, finish=False)
    tr = n.new("ShaderNodeBsdfTranslucent")
    n.set(tr.inputs["Color"], n.mix(1.0, col, (1.8, 2.0, .9), "MULTIPLY"))
    mx = n.new("ShaderNodeMixShader")
    mx.inputs[0].default_value = .35
    n.link(s, mx.inputs[1])
    n.link(tr.outputs[0], mx.inputs[2])
    n.link(mx.outputs[0], n.out.inputs[0])


def tower_shell(name, night):
    """Pale board-marked concrete: cast panels with dark joints, rain streaks, stains, floodlit from the terraces."""
    n = Nodes(name)
    g = n.new("ShaderNodeNewGeometry")
    p = g.outputs["Position"]
    col, r = n.scan("concrete_wall_007", 22.0, p)
    fine, _ = n.scan("concrete_wall_008", 6.0, p, rough=False)
    v = n.math("ADD", n.math("MULTIPLY", lum(n, col), .75), n.math("MULTIPLY", lum(n, fine), .6))
    pale = n.mix(1.0, (.92, .91, .88), n.ramp(v, .15, .75, .4, .95), "MULTIPLY")
    z = n.z()
    lift = n.math("FRACT", n.math("DIVIDE", z, 7.6))
    joint = n.math("SUBTRACT", 1.0, n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", lift, .5)), .455, .49))
    cell = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")
    sp = n.new("ShaderNodeSeparateXYZ")
    n.link(p, sp.inputs[0])
    cv = n.new("ShaderNodeCombineXYZ")
    n.link(n.math("FLOOR", n.math("DIVIDE", sp.outputs[0], 9.0)), cv.inputs[0])
    n.link(n.math("FLOOR", n.math("DIVIDE", sp.outputs[1], 9.0)), cv.inputs[1])
    n.link(n.math("FLOOR", n.math("DIVIDE", z, 7.6)), cv.inputs[2])
    n.link(cv.outputs[0], cell.inputs["Vector"])
    pale = n.mix(1.0, pale, n.math("ADD", .8, n.math("MULTIPLY", cell.outputs["Value"], .28)), "MULTIPLY")  # every cast a shade apart
    pale = n.mix(n.math("MULTIPLY", n.math("SUBTRACT", 1.0, joint), .55), pale, (.2, .19, .17))
    streak = n.ramp(n.noise(p, .16, 6, .68, (1, 1, .07)), .47, .72)
    pale = n.mix(n.math("MULTIPLY", streak, .62), pale, (.2, .18, .14))
    moss = n.math("MULTIPLY", n.ramp(n.noise(p, .05, 6, .7), .55, .72), .4)
    pale = n.mix(moss, pale, (.11, .13, .07))
    h = n.math("DIVIDE", z, 380.0)
    wash = n.math("ADD", n.ramp(h, .0, .5, 1.0, .2), n.ramp(h, .55, 1.0, 0, .12))
    pools = n.ramp(n.noise(p, .03, 3, .5), .35, .65, .45, 1.25)
    bump = n.bump(lum(n, fine), .6, .25, n.bump(joint, .8, .35))
    n.bsdf(pale, r, normal=bump, emit=n.mix(1.0, pale, (1.0, .88, .72), "MULTIPLY"), strength=n.math("MULTIPLY", n.math("MULTIPLY", wash, pools), .26 * night))
    n.mat.cycles.emission_sampling = "NONE"


def hall_window(name):
    """Panes of a shed or a works: one looks through dust into a dim hall with posts, stacked goods and the daylight of the windows
    on its far side. Worked out from the place in the world, so any pane may have it, whatever its UVs. Unreal: Paper 7."""
    n = Nodes(name)
    g = n.new("ShaderNodeNewGeometry")
    right = n.new("ShaderNodeVectorMath", operation="CROSS_PRODUCT")
    right.inputs[0].default_value = (0, 0, 1)
    n.link(g.outputs["True Normal"], right.inputs[1])

    def along(what, a):
        d = n.new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
        n.link(what, d.inputs[0])
        n.link(a, d.inputs[1]) if not isinstance(a, tuple) else setattr(d.inputs[1], "default_value", a)
        return X(n, d.outputs["Value"])
    look, place = g.outputs["Incoming"], g.outputs["Position"]
    u, v = along(place, right.outputs[0]), along(place, (0, 0, 1))
    dw = along(look, g.outputs["True Normal"]).abs().max(.2)
    dx, dz = along(look, right.outputs[0]) * -1.0 / dw, along(look, (0, 0, 1)) * -1.0 / dw
    x, y, x2, y2 = u + dx * 6.0, v + dz * 6.0, u + dx * 2.0, v + dz * 2.0
    fx, fy = (x / 2.2).fract(), (y / 3.4).fract()
    far = (fx > .16) * (fx < .84) * (fy > .3) * (fy < .85) * (((fx * 6.0).fract() > .12) * ((fy * 7.5).fract() > .14))
    pick = ((x2 / 1.3).floor() * 12.9898).sin() * 43758.5
    tall = pick.fract() * .55
    goods = ((y2 / 3.4).fract() < tall) * (((x2 / 1.3).fract() > .05) * ((y2 / .55).fract() > .07))
    post = (x2 / 4.4).fract() < .05
    deep = .05 + .08 * fy + far * .55
    deep = goods.mix(deep, .06 + .2 * (pick * 7.7).fract())
    deep = post.mix(deep, .03)
    film = X(n, n.ramp(n.noise(n.pos(), 1.0, 5, .65, (5.0, 5.0, .8)), .38, .78))
    base = n.mix(1.0, (.95, .93, .85), deep.s, "MULTIPLY")
    n.bsdf(n.mix((.06 + film * .26).s, base, (.17, .16, .14)), (.07 + film * .3).s, normal=n.bump(n.noise(n.pos(), 3.2, 2), .05, .02), spec=.75)


def tower_glass(name, strength):
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    wn = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="3D")
    cv = n.new("ShaderNodeCombineXYZ")
    n.link(n.math("FLOOR", s.outputs[0]), cv.inputs[0])
    n.link(n.math("FLOOR", s.outputs[1]), cv.inputs[1])
    n.link(n.math("MULTIPLY", n.attr("seed"), 50.0), cv.inputs[2])
    n.link(cv.outputs[0], wn.inputs["Vector"])
    floor = n.new("ShaderNodeTexWhiteNoise", noise_dimensions="1D")
    n.link(n.math("FLOOR", n.math("DIVIDE", s.outputs[1], 2.0)), floor.inputs["W"])
    on = n.math("LESS_THAN", wn.outputs["Value"], n.ramp(floor.outputs["Value"], .2, 1.0, .03, .36))
    fu, fv = n.math("FRACT", s.outputs[0]), n.math("FRACT", s.outputs[1])
    pane = n.math("MULTIPLY", n.math("MULTIPLY", n.math("GREATER_THAN", fu, .1), n.math("LESS_THAN", fu, .9)), n.math("LESS_THAN", fv, .55))
    warm = n.mix(n.math("FRACT", n.math("MULTIPLY", wn.outputs["Value"], 41.0)), (1, .42, .13), (1, .66, .34))
    # Soft-cornered panes with a bar, each room brightest under its own lamp.
    a, b, r1 = X(n, fu) - .5, X(n, fv) - .275, (X(n, wn.outputs["Value"]) * 53.1).fract()
    pane = 1.0 - (((a.abs() - .29).max(0.0).pow(2.0) + (b.abs() - .165).max(0.0).pow(2.0)).pow(.5) - .1).step(-.02, .02)
    at = a - (r1 - .5) * .6
    # By day: a room, a pair of curtains or a blind behind every pane, by chance.
    r2, r3 = (X(n, wn.outputs["Value"]) * 17.3).fract(), (X(n, wn.outputs["Value"]) * 7.9).fract()
    dyes = n.palette_at(r3.s, [(.95, .42, .16), (.86, .24, .1), (.95, .66, .36), (.5, .56, .28), (.35, .52, .6), (.9, .5, .4)])
    room = n.mix(1.0, (.95, .87, .75), (.05 + .2 * b.step(-.2, .2)).s, "MULTIPLY")
    drape = n.mix(1.0, n.mix(.5, (.8, .76, .68), dyes), (.18 + .08 * (a * 90.0).sin()).s, "MULTIPLY")
    day = n.mix(((r2 > .25) * (r2 < .8) * (a.abs() > .13 + .2 * r3)).s, room, drape)
    day = n.mix(((r2 < .25) * (b > .22 * r3 - .12)).s, day, (.24, .22, .19))
    day = n.mix((pane * (a.abs() > .02)).s, (.03, .035, .04), day)
    pane = pane * (1.0 - (a.abs() < .02) * .8) * X(n, n.math("DIVIDE", .32, (.18 + at * at * 2.2 + (b - .14) * (b - .14) * 3.0).s)).min(1.6)
    n.bsdf(day, .12, emit=warm, strength=n.math("MULTIPLY", n.math("MULTIPLY", on, pane.s), strength))
    n.mat.cycles.emission_sampling = "NONE"


def fish(name):
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    vc = n.new("ShaderNodeVertexColor", layer_name="Col")
    back = n.ramp(s.outputs[1], .3, .75)
    col = n.mix(back, (.62, .55, .46), vc.outputs[0])
    v = n.new("ShaderNodeTexVoronoi")
    n.link(n.scale(uv.outputs[0], (46, 26, 1)), v.inputs["Vector"])
    v.inputs["Scale"].default_value = 1.0
    scales = v.outputs["Distance"]
    head = n.math("LESS_THAN", s.outputs[0], .24)
    shade = n.ramp(scales, .1, .75, 1.15, .45)
    col = n.mix(n.math("SUBTRACT", .85, n.math("MULTIPLY", head, .6)), col, n.mix(1.0, col, shade, "MULTIPLY"))
    gill = n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", s.outputs[0], .245)), .0, .018, .7, 0)
    col = n.mix(gill, col, (.08, .02, .015))
    col = n.hue(col, .02, .2)
    n.bsdf(col, .2, .15, n.bump(scales, .4, .003), .8)


def simple(name, colour, rough=.5, metal=0.0, spec=.5, trans=0.0):
    n = Nodes(name)
    n.bsdf(colour, rough, metal, spec=spec)
    if trans:
        n.t.nodes["Principled BSDF"].inputs["Transmission Weight"].default_value = trans


def clear_glass(name, tint=(.93, .96, .95), rough=.04, solid=0.0):
    """Thin pressed glass: one looks through it, and it shines where one sees it from the side. solid: coloured glass, that share of it in its own colour."""
    n = Nodes(name)
    n.bsdf(tint, rough, spec=.5)
    out = next(q for q in n.t.nodes if q.type == "OUTPUT_MATERIAL")
    clear, mix, fres = n.new("ShaderNodeBsdfTransparent"), n.new("ShaderNodeMixShader"), n.new("ShaderNodeFresnel")
    shine = n.new("ShaderNodeBsdfGlossy")
    shine.inputs["Roughness"].default_value = rough
    n.set(clear.inputs[0], tint)
    side, ior = n.new("ShaderNodeNewGeometry"), n.new("ShaderNodeMapRange")  # a pane is one face: from behind it must not act as the inside of a block
    ior.inputs["To Min"].default_value, ior.inputs["To Max"].default_value = 1.5, 1 / 1.5
    n.link(side.outputs["Backfacing"], ior.inputs["Value"])
    n.link(ior.outputs["Result"], fres.inputs["IOR"])
    n.link(fres.outputs[0], mix.inputs[0])
    n.link(clear.outputs[0], mix.inputs[1])
    n.link(shine.outputs[0], mix.inputs[2])
    if solid > 0.0:
        body, own = n.new("ShaderNodeBsdfDiffuse"), n.new("ShaderNodeMixShader")
        n.set(body.inputs[0], tint)
        n.set(clear.inputs[0], (1, 1, 1))
        own.inputs[0].default_value = solid
        n.link(clear.outputs[0], own.inputs[1])
        n.link(body.outputs[0], own.inputs[2])
        n.link(own.outputs[0], mix.inputs[1])
    n.link(mix.outputs[0], out.inputs[0])


def steam(name, colour=(1, .8, .6)):
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    g = n.new("ShaderNodeNewGeometry")
    w = n.ramp(n.noise(g.outputs["Position"], 2.6, 6, .62, (1, 1, .55)), .44, .72)
    side = n.math("SUBTRACT", 1.0, n.math("POWER", n.math("ABSOLUTE", n.math("SUBTRACT", n.math("MULTIPLY", s.outputs[0], 2.0), 1.0)), 1.5))
    fade = n.math("MULTIPLY", n.ramp(s.outputs[1], 0, .1), n.ramp(s.outputs[1], .35, 1.0, 1, 0))
    a = n.math("MULTIPLY", n.math("MULTIPLY", w, side), n.math("MULTIPLY", fade, .26))
    d = n.new("ShaderNodeBsdfDiffuse")
    d.inputs[0].default_value = (.9, .9, .9, 1)
    tl = n.new("ShaderNodeBsdfTranslucent")
    tl.inputs[0].default_value = (.95, .95, .95, 1)
    add = n.new("ShaderNodeMixShader")
    n.link(d.outputs[0], add.inputs[1])
    n.link(tl.outputs[0], add.inputs[2])
    tr = n.new("ShaderNodeBsdfTransparent")
    mx = n.new("ShaderNodeMixShader")
    n.link(a, mx.inputs[0])
    n.link(tr.outputs[0], mx.inputs[1])
    n.link(add.outputs[0], mx.inputs[2])
    n.link(mx.outputs[0], n.out.inputs[0])


SKINS = [(.52, .39, .3), (.42, .29, .21), (.31, .2, .14), (.66, .52, .42), (.23, .145, .1), (.46, .33, .25), (.58, .45, .35)]


def flowers(n, col, at, share):
    """A printed cloth: big blossoms and small leaves in two sizes, on this share of the figures."""
    has = n.math("LESS_THAN", n.math("FRACT", n.math("MULTIPLY", n.attr("seed"), 23.7)), share)
    for scale, size, inks in ((21.0, .27, ((.62, .42, .12), (.45, .1, .07))), (38.0, .22, ((.08, .15, .06), (.6, .52, .38)))):
        v = n.new("ShaderNodeTexVoronoi")
        n.link(at, v.inputs["Vector"])
        v.inputs["Scale"].default_value = scale
        wob = n.math("ADD", v.outputs["Distance"], n.math("MULTIPLY", n.math("SUBTRACT", n.noise(at, scale * 4, 2), .5), .35))
        sep = n.new("ShaderNodeSeparateColor")
        n.link(v.outputs["Color"], sep.inputs[0])
        ink = n.mix(n.math("GREATER_THAN", sep.outputs[0], .5), inks[0], inks[1])
        col = n.mix(n.math("MULTIPLY", n.math("MULTIPLY", has, n.ramp(wob, size, size + .07, .62, 0)), n.math("GREATER_THAN", sep.outputs[1], .25)), col, ink)
    return col


# Fighting gear keeps its own picture: file, normal map, weave scan and how far it repeats, roughness.
GEAR = {"TacticalVest": ("Tactical_Vest.png", "Tactical_Vest_NRM.png", "hessian_230", .055, .8), "VikingTunic": ("TUNIC_Viking.png", None, "hessian_230", .07, .72),
        "VikingPants": ("PantsViking.png", None, "hessian_230", .05, .66)}


def gear(g, garment, maps):
    """A piece of the game's fighting gear, with a season on the sand in it: weave, folds that pull across the body, pale worn edges, sweat and dust."""
    _, bumps, weave, tile, rough = GEAR[garment]
    n = Nodes("P_%s_G_%s" % (g, garment))
    uv = n.new("ShaderNodeUVMap")
    path = next(f for f in sorted(maps) if os.path.basename(f) == GEAR[garment][0])
    p = n.new("ShaderNodeTexCoord").outputs["Object"]
    col = n.image(path, uv.outputs[0], box=False)
    cloth, _ = n.scan(weave, tile, p)
    thread = lum(n, cloth)
    col = n.mix(1.0, n.mix(1.0, col, (.62, .5, .42) if garment == "TacticalVest" else (1.5, 1.45, 1.35), "MULTIPLY"), n.ramp(thread, .05, .5, .55, 1.25), "MULTIPLY")
    col = n.mix(n.math("MULTIPLY", n.ramp(n.noise(p, 5.0, 7, .7), .5, .7), .55), col, (.34, .24, .14))  # dust rubbed in
    col = n.mix(n.math("MULTIPLY", n.ramp(n.noise(p, 3.2, 5, .6), .54, .7), .5), col, (.45, .38, .33), "MULTIPLY")  # sweat, old stains
    # Folds: long soft ones slung across the body, short sharp ones over them.
    folds = n.math("ADD", n.math("MULTIPLY", n.noise(p, 7.0, 3, .5, (.7, .7, 2.4)), 1.0), n.math("MULTIPLY", n.noise(p, 21.0, 3, .5, (.6, .6, 1.9)), .3))
    seams = None
    if bumps and os.path.exists(os.path.join(os.path.dirname(path), bumps)):
        nm = n.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = 1.6
        n.link(n.image(os.path.join(os.path.dirname(path), bumps), uv.outputs[0], True, box=False), nm.inputs["Color"])
        seams = nm.outputs[0]
    bend = n.bump(folds, .75, .035, seams)
    n.bsdf(col, rough, spec=.25, normal=n.bump(thread, .55, .002, bend))


def people(root):
    """The game's own skin scans, hair and garment textures; tone and dye vary per figure."""
    for g, name in (("F", "CreatorFemale"), ("M", "CreatorMale")):
        d = os.path.join(root, name)
        n = Nodes("P_SKIN_" + g)
        uv = n.new("ShaderNodeUVMap")
        tex = n.image(os.path.join(d, "skin_scan.png"), uv.outputs[0], box=False)
        tone = n.palette(SKINS, "tone")
        col = n.mix(1.0, n.mix(.45, tex, n.mix(1.0, tex, (1.5, 1.35, 1.25), "MULTIPLY")), tone, "MULTIPLY")
        col = n.mix(1.0, col, (1.7, 1.75, 1.8), "MULTIPLY")
        n.bsdf(col, .4, spec=.45)
        b = n.t.nodes["Principled BSDF"]
        b.inputs["Subsurface Weight"].default_value = .12
        b.inputs["Subsurface Radius"].default_value = (.012, .004, .002)
        for f in glob.glob(os.path.join(d, name + ".fbm", "*.png")):
            stem = os.path.basename(f).split("_diff")[0].split(".")[0]
            stem = "afro01" if stem == "afro" else stem  # the mesh and its texture are named differently
            hair = "P_LASH" if "eyebrow" in stem else "P_EYE" if stem == "brown_eye" else "P_HAIR_" + stem
            n = Nodes(hair)
            uv = n.new("ShaderNodeUVMap")
            t = n.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(f, check_existing=True)
            n.link(uv.outputs[0], t.inputs[0])
            if stem == "brown_eye":
                n.bsdf(t.outputs[0], .1, spec=.8)
            else:
                dye = n.palette([(.03, .02, .014), (.012, .01, .009), (.055, .03, .017), (.02, .014, .011), (.1, .055, .025), (.018, .013, .01), (.075, .068, .06)], "tone")
                v = n.ramp(lum(n, t.outputs[0]), 0, .5, .35, 1.6)
                n.bsdf(n.mix(1.0, dye, v, "MULTIPLY"), .4, alpha=t.outputs[1], spec=.4)
        for gd in glob.glob(os.path.join(d, "Garments", "*", "")):
            garment = os.path.basename(gd[:-1])
            maps = [f for f in glob.glob(os.path.join(gd, "*.fbm", "*")) if not any(k in f.lower() for k in ("norm", "_nor", "bump", "spec", "disp", "_ao"))]
            if garment in GEAR:
                gear(g, garment, maps or glob.glob(os.path.join(root, "Creator*", "Garments", garment, "*.fbm", GEAR[garment][0])))
                continue
            n = Nodes("P_%s_G_%s" % (g, garment))
            uv = n.new("ShaderNodeUVMap")
            low = garment.startswith("Pants")
            col = n.palette([(.2, .15, .1), (.1, .1, .11), (.3, .24, .17), (.13, .15, .18), (.17, .1, .07), (.24, .22, .18)] if low else SHIRTS, "dye2" if low else "style")
            if garment in ("FishingHat", "FlatCap"):  # straw, felt and faded cloth
                col = n.palette([(.2, .13, .06), (.05, .045, .04), (.11, .1, .07), (.14, .07, .04)], "dye2")
            alpha = None
            if maps:
                t = n.new("ShaderNodeTexImage")
                t.image = bpy.data.images.load(sorted(maps)[0], check_existing=True)
                n.link(uv.outputs[0], t.inputs[0])
                px = np.empty(len(t.image.pixels), np.float32)
                t.image.pixels.foreach_get(px)
                px = px.reshape(-1, t.image.channels)
                shown = px[px[:, 3] > .5] if t.image.channels == 4 and (px[:, 3] > .5).any() else px
                mean = np.where(shown[:, :3] <= .04045, shown[:, :3] / 12.92, ((shown[:, :3] + .055) / 1.055) ** 2.4).dot((.2126, .7152, .0722)).mean()
                v = n.math("ADD", .3, n.math("MULTIPLY", lum(n, t.outputs[0]), .7 / max(.004, mean)))  # only the weave and folds: the dye sets the colour
                col = n.mix(.8, col, n.mix(1.0, col, v, "MULTIPLY"))
                alpha = t.outputs[1] if garment in ("Blouse", "Tank") else None
            tc = n.new("ShaderNodeTexCoord")
            if not low and "Hat" not in garment and "Cap" not in garment:  # some shirts and dresses have flowers printed on them
                col = flowers(n, col, tc.outputs["Object"], .5)
            stain = n.ramp(n.noise(tc.outputs["Object"], 6.0, 6, .65), .45, .72)
            col = n.mix(n.math("MULTIPLY", stain, .6), col, (.24, .18, .12), "MULTIPLY")
            wrinkle = n.noise(tc.outputs["Object"], 9.0, 4, .55, (1, 1, .5))
            n.bsdf(col, .82, spec=.2, alpha=alpha, normal=n.bump(wrinkle, .5, .02))
    n = Nodes("P_DRESS")  # the skirt of a dress: the same dye and flowers as the top it is sewn to
    tc = n.new("ShaderNodeTexCoord")
    col = flowers(n, n.palette(SHIRTS, "style"), tc.outputs["Object"], .5)
    col = n.mix(n.math("MULTIPLY", n.ramp(n.noise(tc.outputs["Object"], 6.0, 6, .65), .45, .72), .6), col, (.24, .18, .12), "MULTIPLY")
    n.bsdf(col, .82, spec=.2, normal=n.bump(n.noise(tc.outputs["Object"], 14.0, 4, .55, (1, 1, .16)), .6, .02))
    n = Nodes("P_APRON")
    tc = n.new("ShaderNodeTexCoord")
    col = flowers(n, n.palette([(.6, .54, .44), (.5, .44, .34), (.3, .08, .06), (.55, .5, .42)], "dye2"), tc.outputs["Object"], .55)
    col = n.mix(n.math("MULTIPLY", n.ramp(n.noise(tc.outputs["Object"], 9.0, 6, .7), .48, .7), .75), col, (.2, .13, .08), "MULTIPLY")
    n.bsdf(col, .85, spec=.2, normal=n.bump(n.noise(tc.outputs["Object"], 11.0, 4, .55, (1, 1, .3)), .5, .02))
    n = Nodes("P_LEATHER")
    p = n.new("ShaderNodeTexCoord").outputs["Object"]
    col = n.palette([(.09, .045, .02), (.05, .03, .02), (.2, .14, .08), (.13, .07, .035)], "tone")
    n.bsdf(n.mix(n.ramp(n.noise(p, 16, 6, .7), .45, .7), col, (.03, .018, .01)), .5, normal=n.bump(n.noise(p, 130, 4, .6), .4, .003))
    simple("P_BLOSSOM", (.85, .78, .6), .6)
    n = Nodes("P_HAFT")  # a club's ash wood, dark where hands and blood have been
    p = n.new("ShaderNodeTexCoord").outputs["Object"]
    grain = n.noise(p, 46.0, 6, .65, (1, 1, .12))
    n.bsdf(n.mix(n.ramp(n.noise(p, 14, 5, .6), .45, .7), n.mix(n.ramp(grain, .3, .7), (.17, .10, .05), (.33, .22, .12)), (.06, .035, .022)), .62, spec=.3, normal=n.bump(grain, .5, .003))
    n = Nodes("P_IRON")
    p = n.new("ShaderNodeTexCoord").outputs["Object"]
    rust = n.ramp(n.noise(p, 30, 7, .7), .5, .66)
    n.bsdf(n.mix(rust, (.30, .29, .28), (.13, .055, .025)), n.ramp(rust, 0, 1, .34, .85), n.ramp(rust, 0, 1, 1.0, .1), normal=n.bump(n.noise(p, 90, 5, .7), .45, .002))
    n = Nodes("P_PAD")  # what one wears on the sand: scorched, padded hide
    col, r = n.scan("hessian_230", .16)
    n.bsdf(n.mix(1.0, col, n.palette([(.62, .24, .12), (.55, .46, .30), (.30, .29, .30)], "dye2"), "MULTIPLY"), n.math("MULTIPLY", r, .8), normal=n.bump(lum(n, col), .6, .01))
    n = Nodes("P_WRAP")
    uv = n.new("ShaderNodeUVMap")
    col = n.palette(CLOTHS[::-1], "dye2")
    w = n.new("ShaderNodeTexWave", bands_direction="Y")
    n.link(n.scale(uv.outputs[0], (1, 7, 1)), w.inputs["Vector"])
    v = n.new("ShaderNodeTexVoronoi")
    n.link(n.scale(uv.outputs[0], (26, 14, 1)), v.inputs["Vector"])
    v.inputs["Scale"].default_value = 1.0
    v.inputs["Randomness"].default_value = 0.0
    has = n.math("GREATER_THAN", n.math("FRACT", n.math("MULTIPLY", n.attr("seed"), 11.3)), .5)
    motif = n.math("MULTIPLY", has, n.math("ADD", n.ramp(v.outputs["Distance"], .18, .24, .6, 0), n.ramp(w.outputs["Fac"], .85, .9, 0, .5)))
    col = n.mix(motif, col, (.6, .5, .36))
    tc = n.new("ShaderNodeTexCoord")
    col = flowers(n, col, tc.outputs["Object"], .35)
    col = n.mix(n.math("MULTIPLY", n.ramp(n.noise(tc.outputs["Object"], 6.0, 6, .65), .45, .72), .5), col, (.28, .22, .15), "MULTIPLY")
    n.bsdf(col, .85, spec=.15, normal=n.bump(n.noise(tc.outputs["Object"], 12.0, 4, .55, (1, 1, .3)), .5, .02))
    simple("P_SANDAL", (.12, .06, .03), .7)
    simple("P_GOLD", (.75, .45, .12), .25, 1.0)
    simple("P_TEETH", (.7, .66, .58), .3)


def plant(name, folder):
    """leaf_<texture>[_<tint>] or bark_<texture>, as the plant library names them: cut-out leaves that let light through."""
    known = bpy.data.materials.get("PL_" + name)
    if known:
        return known
    leafy, tex = name.startswith("leaf_"), name.split("_", 1)[1]
    tint = (1, 1, 1)
    path = os.path.join(folder, tex + "_diff.png")
    if not os.path.exists(path):
        tex, _, look = tex.rpartition("_")
        tint = {"dead": (1.35, .92, .55), "dying": (2.0, 1.4, .5), "young": (1.3, 1.6, .7), "orange": (1.5, .62, .3)}.get(look, tint)
        path = os.path.join(folder, tex + "_diff.png")
        path = path if os.path.exists(path) or not leafy else os.path.join(folder, "s_broad_diff.png")
    if not os.path.exists(path) and not leafy:  # its own bark isn't in this copy of the library
        scan_mat("PL_" + name, "moss_wood", .9, (.75, .7, .62), rough=1.0, grime=0)
        return bpy.data.materials["PL_" + name]
    n = Nodes("PL_" + name)
    uv = n.new("ShaderNodeUVMap")
    t = n.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(path, check_existing=True)
    n.link(uv.outputs[0], t.inputs[0])
    col = n.hue(n.mix(1.0, t.outputs[0], tint, "MULTIPLY"), .02, .22)
    if not leafy:
        n.bsdf(col, .85, normal=n.bump(lum(n, t.outputs[0]), .5, .01), spec=.25)
        return n.mat
    s = n.bsdf(col, .42, normal=n.bump(lum(n, t.outputs[0]), .3, .004), spec=.45, finish=False)
    tr, clear = n.new("ShaderNodeBsdfTranslucent"), n.new("ShaderNodeBsdfTransparent")
    n.set(tr.inputs["Color"], n.mix(1.0, col, (1.5, 1.7, .8), "MULTIPLY"))
    a, b = n.new("ShaderNodeMixShader"), n.new("ShaderNodeMixShader")
    a.inputs[0].default_value = .35
    n.link(s, a.inputs[1])
    n.link(tr.outputs[0], a.inputs[2])
    n.link(n.math("GREATER_THAN", t.outputs[1], .33), b.inputs[0])
    n.link(clear.outputs[0], b.inputs[1])
    n.link(a.outputs[0], b.inputs[2])
    n.link(b.outputs[0], n.out.inputs[0])
    return n.mat


def stained_concrete(name, sid, second, tile, tint, fine=1.0):
    """Cast concrete after fifty wet seasons: board marks, rust runs, black drip marks, moss low down, patches gone to the aggregate."""
    n = Nodes(name)
    p = n.pos()
    col, r = n.scan(sid, tile, p)
    worn, _ = n.scan(second, tile * .7, p, rough=False)
    spall = n.ramp(n.noise(p, .55 * fine, 6, .62), .56, .6)
    height = n.math("SUBTRACT", lum(n, col), n.math("MULTIPLY", spall, .5))
    col = n.mix(1.0, col, tint, "MULTIPLY")
    col = n.mix(spall, col, n.mix(1.0, worn, (.8, .72, .6) if fine == 1.0 else tuple(.6 * t for t in tint), "MULTIPLY"))
    lift = n.math("FRACT", n.math("DIVIDE", n.z(), 2.4))
    joint = n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", lift, .5)), .478, .492)
    col = n.mix(n.math("MULTIPLY", joint, .5), col, (.1, .085, .07))
    drip = n.ramp(n.noise(p, 1.9 * fine, 7, .7, (1, 1, .05 * fine)), .43, .55)
    col = n.mix(n.math("MULTIPLY", drip, .84), col, (.06, .055, .048))
    rust = n.math("MULTIPLY", n.ramp(n.noise(p, 1.1 * fine, 6, .7, (1, 1, .07)), .53, .62), n.ramp(n.noise(p, .3 * fine, 3), .42, .54))
    col = n.mix(n.math("MULTIPLY", rust, .8), col, (.34, .125, .035))
    low = n.ramp(n.math("ADD", n.z(), n.math("MULTIPLY", n.noise(p, 1.2 * fine, 5, .7), 5.0 / fine)), 2.2 / fine, 6.0 / fine, 1, 0)
    col = n.mix(n.math("MULTIPLY", low, .75), col, (.055, .068, .03))
    col, _ = n.weathered(col)
    n.bsdf(col, n.math("MULTIPLY", r, n.math("SUBTRACT", 1.0, n.math("MULTIPLY", drip, .4))), 0.0, n.bump(height, .8, .03, n.bump(joint, -.6, .02)), .45)


def armour(name):
    """Off-white enamel over steel: chipped at the edges, rain-streaked, with a scanned scratch pattern."""
    n = Nodes(name)
    p = n.new("ShaderNodeTexCoord").outputs["Object"]
    col, r = n.scan("rusty_painted_metal", .5, p)
    g = n.new("ShaderNodeNewGeometry")
    edge = n.ramp(n.math("ADD", g.outputs["Pointiness"], n.math("MULTIPLY", n.noise(p, 40, 4, .7), .06)), .56, .6)
    paint = n.mix(1.0, (.66, .6, .48), n.ramp(lum(n, col), .02, .4, .6, 1.1), "MULTIPLY")
    grime = n.ramp(n.noise(p, 9, 6, .7, (1, 1, .35)), .5, .72)
    paint = n.mix(n.math("MULTIPLY", grime, .5), paint, (.24, .18, .11))
    chip = n.math("MAXIMUM", edge, n.ramp(n.noise(p, 26, 5, .75), .68, .7))
    soot = n.math("MULTIPLY", n.ramp(n.noise(p, 7, 7, .75), .46, .62), .75)
    paint = n.mix(soot, paint, (.13, .1, .065))
    n.bsdf(n.mix(chip, paint, (.3, .26, .22)), n.ramp(chip, 0, 1, .3, .45), n.math("MULTIPLY", chip, .8), n.bump(chip, -.4, .002), .5)


def helmet(name, picture):
    """The game's Cataphract helmet in guard colours: its painted steel turns off-white, its dark parts stay dark."""
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    t = n.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(picture, check_existing=True)
    n.link(uv.outputs[0], t.inputs[0])
    v = lum(n, t.outputs[0])
    paint = n.ramp(v, .035, .075)
    col = n.mix(paint, (.02, .019, .018), n.mix(1.0, (.66, .6, .48), n.ramp(v, .05, .3, .6, 1.2), "MULTIPLY"))
    n.bsdf(col, n.ramp(paint, 0, 1, .22, .32), 0.0, n.bump(v, .4, .002), .5)


def light_panel(name, strength):
    """Slow folds of pale light, like silk in water."""
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    bend = n.math("ADD", s.outputs[0], n.math("MULTIPLY", n.math("SINE", n.math("ADD", n.math("MULTIPLY", s.outputs[1], 5.2), n.math("MULTIPLY", n.attr("seed"), 9.0))), .26))
    total = 0.0
    for k, (at, wide) in enumerate(((.36, .016), (.44, .05), (.56, .014), (.5, .1), (.7, .012))):
        d = n.math("ABSOLUTE", n.math("SUBTRACT", n.math("ADD", bend, n.math("MULTIPLY", s.outputs[1], .05 * k)), at))
        total = n.math("ADD", total, n.math("MULTIPLY", n.math("POWER", n.ramp(d, 0, wide, 1, 0), 2.2), .9 - .16 * k))
    depth = n.ramp(n.math("ADD", n.noise(n.pos(), .7, 3, .5), n.math("MULTIPLY", s.outputs[1], .2)), .4, .8, .02, .1)  # smoky brown glass behind the ribbons
    n.bsdf((.02, .016, .013), .3, emit=n.mix(n.ramp(total, .05, 1.0), (1.0, .56, .3), (1.0, .88, .72)), strength=n.math("MULTIPLY", n.math("ADD", total, depth), strength), spec=.25)


def mist_bank(name, colour):
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    g = n.new("ShaderNodeNewGeometry")
    w = n.ramp(n.noise(g.outputs["Position"], .012, 3, .5, (1, 1, 2.4)), .36, .68)
    edge = n.math("MULTIPLY", n.math("MULTIPLY", n.ramp(s.outputs[0], 0, .25), n.ramp(s.outputs[0], .75, 1, 1, 0)), n.math("MULTIPLY", n.ramp(s.outputs[1], 0, .3), n.ramp(s.outputs[1], .3, 1, 1, 0)))
    a = n.math("MULTIPLY", n.math("MULTIPLY", w, edge), .8)
    e, t, mx = n.new("ShaderNodeEmission"), n.new("ShaderNodeBsdfTransparent"), n.new("ShaderNodeMixShader")
    e.inputs[0].default_value = (*colour, 1)
    n.link(a, mx.inputs[0])
    n.link(t.outputs[0], mx.inputs[1])
    n.link(e.outputs[0], mx.inputs[2])
    n.link(mx.outputs[0], n.out.inputs[0])
    n.mat.cycles.emission_sampling = "NONE"


def flame(name, strength):
    """Tongue of fire: white-yellow and thin at the root, orange above, gone at the edges and the tip."""
    n = Nodes(name)
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    side = n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", s.outputs[0], .5)), .12, .5, 1, 0)
    a = n.math("MULTIPLY", side, n.ramp(s.outputs[1], .35, 1.0, .75, 0))
    e, t, mx = n.new("ShaderNodeEmission"), n.new("ShaderNodeBsdfTransparent"), n.new("ShaderNodeMixShader")
    n.set(e.inputs[0], n.mix(s.outputs[1], (1.0, .5, .14), (1.0, .14, .015)))
    e.inputs[1].default_value = strength
    n.link(a, mx.inputs[0])
    n.link(t.outputs[0], mx.inputs[1])
    n.link(e.outputs[0], mx.inputs[2])
    n.link(mx.outputs[0], n.out.inputs[0])
    n.mat.cycles.emission_sampling = "NONE"


def build_all(night=1.0, wet=.6):
    build_ours(night, wet)
    OURS.update(m.name for m in bpy.data.materials)


def build_ours(night=1.0, wet=.6):
    """night 0..1: how much the lamps matter against the sky."""
    e = .15 + .85 * night
    for i in range(len(FINISHES)):
        plaster("FINISH@%d" % i, i)
    scan_mat("CONC", "concrete_wall_008", 2.2, (.95, .9, .82), grime=1.1, base=True)
    scan_mat("RUST", "rusty_metal_04", .9, (.62, .55, .5), rough=.8, metal=.25, grime=0)
    scan_mat("PIPE", "rusty_painted_metal", 1.1, (.75, .68, .6), rough=.75, metal=.3, grime=.5)
    scan_mat("SHEET", "worn_corrugated_iron", 2.4, rough=.8, metal=.25, grime=.8, palette=SHEETS)
    scan_mat("SHUTTER", "painted_metal_shutter", 2.0, rough=.75, metal=.15, grime=.8, palette=SHUTTERS)
    scan_mat("SHUTTERBOX", "rusty_painted_metal", 1.5, (.6, .56, .5), rough=.8, metal=.2, grime=.8)
    scan_mat("LOUVRE", "rusty_painted_metal", 1.3, (.55, .62, .6), rough=.8, metal=.2, grime=.7)
    scan_mat("ST_SHELL", "painted_concrete_02", 2.2, (1.5, 1.52, 1.5), rough=.75, metal=.05, grime=.6)  # the homes of the Stacks; each has its own paint in the vertex colours
    scan_mat("VN_SOLAR", "square_tiled_wall", 1.25, (.05, .075, .15), rough=.3, metal=.4, grime=.25, strength=.15)
    scan_mat("HG_TILE", "worn_plaster_wall", 1.1, (1.0, .42, .26), rough=.95, grime=.5, strength=.35)  # clay tiles; the piece has their shape
    scan_mat("HG_POOLTILE", "square_tiled_wall", 1.1, (.35, .85, .9), rough=.4, grime=.05, strength=.2)
    scan_mat("HG_RENDER", "concrete_wall_007", 2.4, (2.3, 2.2, 2.0), grime=.3)  # limewashed walls that stand by themselves
    scan_mat("FU_BRICK", "red_brick_plaster_patch_02", 1.9, (.62, .58, .56), grime=.7, strength=.8)
    scan_mat("SHUTTERWOOD", "distressed_painted_planks", 1.6, (.45, .6, .55), grime=.6)
    scan_mat("PAINTWOOD", "distressed_painted_planks", 1.4, (.5, .56, .45), grime=.5)
    scan_mat("WOOD", "worn_planks", 1.5, (.6, .44, .32), rough=.75, grime=.3)
    scan_mat("MOSS", "moss_wood", .9, (.5, .55, .5), rough=1.0, grime=0, strength=1.0)
    scan_mat("EARTH", "dirty_concrete", 1.6, (.2, .155, .11), rough=1.0, grime=.3, strength=1.0)
    scan_mat("PLANKS", "worn_planks", 1.9, (.55, .42, .33), grime=.7, base=True)
    scan_mat("WOODPOLE", "wood_textured_concrete", .8, (.34, .22, .14), grime=.4)
    scan_mat("TILEFLOOR", "square_tiled_wall", 1.6, (.7, .62, .5), rough=.6, grime=.5)
    scan_mat("INTERIOR", "worn_plaster_wall", 2.2, (.85, .72, .52), grime=.5)
    scan_mat("KERB", "concrete_wall_005", 1.7, (.7, .67, .6), grime=.9)
    scan_mat("ROOF", "dirty_concrete", 3.0, (.55, .53, .5), grime=.8)
    scan_mat("FRAME", "rusty_painted_metal", .9, (.4, .4, .36), rough=.8, metal=.1, grime=.3)
    scan_mat("SIGNFRAME", "rusty_painted_metal", .7, (.5, .46, .36), rough=.6, metal=.4, grime=.3)
    scan_mat("STEEL", "rusty_metal_04", 1.4, (1.5, 1.6, 1.7), rough=.45, metal=.85, grime=0)
    scan_mat("PODIUM", "concrete_slab_wall_02", 9.0, (.7, .68, .62), grime=.5)
    scan_mat("HALL", "concrete_wall_007", 3.4, (1.2, 1.15, 1.03), grime=.6, base=True)
    scan_mat("HALLTRIM", "concrete_wall_007", 2.5, (1.45, 1.4, 1.26), grime=.6)
    scan_mat("HALLROOF", "worn_corrugated_iron", 2.0, (.55, .27, .18), rough=.95, grime=.6)
    tower_shell("TOWERSHELL", night)
    leaf("TOWERLEAF", 1.9)
    scan_mat("HALLGOLD", "concrete_wall_007", 1.2, (1.9, 1.2, .45), rough=.45, metal=.85, grime=.3)
    scan_mat("HALLDOME", "concrete_wall_007", 2.0, (.62, .55, .42), rough=.6, metal=.35, grime=.9)
    stained_concrete("PIERCONC", "concrete_wall_007", "concrete_layers_02", 3.2, (1.3, 1.34, 1.34))
    armour("G_PLATE")
    picture = os.path.join(SCANS, "guard", "Apparel_CataphractHelmet_BaseColor.png")
    if os.path.exists(picture):
        helmet("G_HELMET", picture)
    picture = os.path.join(SCANS, "guard", "Gun_ChargeRifle_BaseColor.png")
    if os.path.exists(picture):
        n = Nodes("G_RIFLE")
        t, uv = n.new("ShaderNodeTexImage"), n.new("ShaderNodeUVMap")
        t.image = bpy.data.images.load(picture, check_existing=True)
        n.link(uv.outputs[0], t.inputs[0])
        n.bsdf(t.outputs[0], .38, .5, n.bump(lum(n, t.outputs[0]), .3, .001))
    scan_mat("G_SUIT", "hessian_230", .12, (.075, .08, .09), rough=.75, grime=.2, strength=.9)
    scan_mat("BLANKET", "hessian_230", .5, (.34, .3, .26), rough=.95, grime=.3, strength=.8)
    scan_mat("BANNER", "hessian_230", .35, (.42, .03, .025), rough=.9, grime=.5, strength=.9)
    glow("BOARDTEXT", (1, .5, .12), 3.2 * e)
    scan_mat("G_GOLD", "concrete_wall_008", .3, (1.25, .78, .3), rough=.4, metal=.95, grime=.25)
    simple("G_VISOR", (.012, .012, .014), .08, 0.0)
    stained_concrete("CONCFINE", "concrete_wall_008", "concrete_layers_02", 1.0, (.74, .7, .62), fine=4.0)
    scan_mat("BRONZE", "concrete_wall_008", .5, (.8, .63, .43), rough=.3, metal=1.0, grime=.5)
    scan_mat("RAILBRASS", "concrete_wall_008", .35, (1.75, 1.4, .95), rough=.5, metal=1.0, grime=1.0, strength=.5)  # rubbed bright by hands
    scan_mat("IRON", "rusty_metal_04", .5, (.22, .2, .19), rough=.6, metal=.8, grime=.2)
    scan_mat("BRICK", "concrete_block_wall_02", .8, (.8, .42, .3), grime=.7)
    scan_mat("SOIL", "dirty_concrete", .7, (.16, .1, .06), rough=1.0, grime=.4)
    light_panel("LIGHTPANEL", 1.7 * e)
    mist_bank("MISTBANK", tuple(c * (.26 + .8 * (1 - night)) for c in (.6, .74, 1.0)))
    glow("TRAILWHITE", (1, .72, .5), 2.2 * e)
    glow("TRAILRED", (1, .1, .05), 3 * e)
    glow("TRAILBLUE", (.3, .5, 1), 3 * e)
    flame("FLAME", 2.6)
    glow("COALS", (1, .2, .03), 2.6)
    lamp_glass("LANTERNGLASS", (1, .3, .055), (1, .55, .2), .32 * e, 3.2 * e, False)
    lamp_glass("PANELGLASS", (1, .27, .045), (1, .5, .16), .3 * e, 2.6 * e, True)
    stained_concrete("CONCDARK", "concrete_layers_02", "concrete_wall_008", .9, (.5, .46, .4), fine=6.0)
    glow("TERRACEGLOW", (1, .66, .36), 1.6 * e)
    ground("PAVING", "rectangular_paving", 2.2, wet - .4, "slab_tiles", slabs=(.9, .6))
    ground("LANE", "rectangular_paving", 2.4, wet - .15, "concrete_pavement_02", dark=.95, slabs=(.72, .46))
    road("ASPHALT", "asphalt_pit_lane", "asphalt_02", "asphalt_track", wet=.5)
    road("ROADPAINT", "asphalt_pit_lane", "asphalt_02", "asphalt_track", paint=1.0, wet=.5)
    ground("YARD", "cracked_concrete_wall", 4.0, wet * .35, "dirty_concrete", slabs=(3.0, 3.0))
    cloth("CLOTH", CLOTHS)
    cloth("TARP", TARPS, .45, tarp=True)
    cloth("AWNING", [(1, 1, 1)], .3)
    lit_window("LITWIN", 1.1 * e)
    lit_window("LITPANE", 1.1 * e, kit_pane=True)
    leaf("LEAF")
    leaf("CANOPY", canopy=True)
    tower_glass("TOWERGLASS", 1.7 * e)
    fish("FISH")
    steam("STEAM")
    glow("GLOW", (1, .5, .18), 16 * e)
    glow("HEADLAMP", (1, .85, .65), 30 * e)
    glow("TAILLAMP", (1, .03, .015), 14 * e)
    simple("CARPAINT", (.05, .05, .055), .3)
    glow("LAMPGLOW", (1, .62, .3), 90 * night)
    lamp_glass("BULBGLASS", (1, .36, .08), (1, .72, .38), 1.6 * e, 20 * e, False, room=True)
    lamp_glass("LAMPGLASS", (1, .5, .18), (1, .78, .5), .8 * e, 8 * e, False, ribs=2 * math.pi * 24)
    glow("TUBEGLASS", (.95, .9, .72), 14 * e)
    dial_glass("DIALGLASS", .95 * e)
    lamp_glass("BELFRYGLASS", (1, .5, .2), (1, .7, .38), .3 * e, 1.4 * e, False, ribs=9)
    scan_mat("LAMPSHELL", "rusty_painted_metal", .8, (.62, .64, .6), rough=.5, metal=.35, grime=.5)
    scan_mat("SHADE", "rusty_painted_metal", .5, (.32, .4, .36), rough=.5, metal=.3, grime=.5)
    hall_window("PANE")
    n = Nodes("LANTERN")
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    core = n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", s.outputs[1], .48)), 0, .55, 1.25, .35)
    ribs = n.ramp(n.math("ABSOLUTE", n.math("SINE", n.math("MULTIPLY", s.outputs[1], 40.8))), 0, .35, .45, 1.0)
    paper = n.ramp(n.noise(n.pos(), 14, 5), .35, .65, .75, 1.1)
    n.bsdf((.6, .35, .2), .7, emit=n.palette(LANTERNS), strength=n.math("MULTIPLY", n.math("MULTIPLY", n.math("MULTIPLY", core, ribs), paper), 1.35 * e))
    n.mat.cycles.emission_sampling = "NONE"
    n = Nodes("SIGNGLOW")
    uv = n.new("ShaderNodeUVMap")
    s = n.new("ShaderNodeSeparateXYZ")
    n.link(uv.outputs[0], s.inputs[0])
    edge = n.math("MULTIPLY", n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", s.outputs[0], .5)), .2, .5, 1, .55),
                  n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", s.outputs[1], .5)), .36, .5, 1, .6))
    tc = n.new("ShaderNodeTexCoord")
    dirt = n.math("MULTIPLY", n.ramp(n.noise(tc.outputs["Object"], 2.6, 9, .74), .32, .66, 1.0, .42), n.ramp(n.noise(tc.outputs["Object"], 14, 6, .7), .55, .7, 1, .6))
    n.bsdf(n.palette(SIGNS), .25, emit=n.palette(SIGNS), strength=n.math("MULTIPLY", n.math("MULTIPLY", n.math("MULTIPLY", edge, dirt), n.attr("lit")), .95 * e))
    n = Nodes("GOODS")
    vc = n.new("ShaderNodeVertexColor", layer_name="Col")
    p = n.pos()  # food and wares: blushed, bruised, freckled, their skins uneven
    c = vc.outputs[0]
    c = n.mix(n.ramp(n.noise(p, 11, 3, .5), .46, .66, 0, .75), c, n.mix(1.0, c, (1.15, .55, .5), "MULTIPLY"))
    c = n.mix(n.ramp(n.noise(p, 8, 3, .5), .5, .3, 0, .6), c, n.mix(1.0, c, (.6, .95, .6), "MULTIPLY"))
    c = n.mix(n.ramp(n.noise(p, 34, 6, .7), .5, .74, 0, .8), c, n.mix(1.0, c, (.3, .22, .16), "MULTIPLY"))
    c = n.mix(n.ramp(n.noise(p, 210, 3, .6), .62, .7, 0, .7), c, n.mix(1.0, c, (.28, .18, .1), "MULTIPLY"))
    n.bsdf(c, n.ramp(n.noise(p, 26, 5, .65), .3, .75, .3, .62), 0.0, n.bump(n.noise(p, 90, 6, .7), .35, .004), .45)
    n = Nodes("VN_FAN")  # the crowd in the stands: skin and cotton, only the colour kept per corner
    vc = n.new("ShaderNodeVertexColor", layer_name="Col")
    p = n.pos()
    c = n.mix(n.ramp(n.noise(p, 9, 4, .6), .4, .7, 0, .35), vc.outputs[0], n.mix(1.0, vc.outputs[0], (.62, .6, .58), "MULTIPLY"))
    n.bsdf(c, .72, 0.0, n.bump(n.noise(p, 240, 3, .6), .2, .002), .3)
    for slot, picture in (("VN_EMBLEM", "IS_Emblem"), ("VN_MEDAL", "IS_Medal"), ("VN_EMBLEMCLOTH", "IS_EmblemCloth")):
        picture_mat(slot, picture + "_col.jpg", picture + "_orm.jpg", picture + "_nor.jpg")
    for slot, picture in (("VN_HULL", "IS_White"), ("VN_HULLGREY", "IS_Grey"), ("VN_HULLDARK", "IS_Dark"), ("VN_HULLSTEEL", "IS_Steel")):  # the imperial ship's plate (venue_vehicle.py)
        picture_mat(slot, picture + "_col.jpg", picture + "_orm.jpg", picture + "_nor.jpg")
    n = Nodes("ICE")
    n.bsdf((.78, .86, .9), .14, spec=.9)
    n.t.nodes["Principled BSDF"].inputs["Transmission Weight"].default_value = .45
    # The big places (venue_stadium.py, venue_garrison.py): painted ship's metal over rust, pale cast ribs, sand, sails.
    scan_mat("VN_WHITE", "grey_plaster_03", 2.1, (1.0, 1.0, 1.0), rough=.7, metal=.15, grime=0.22, palette=[(.80, .78, .735), (.76, .73, .67), (.82, .80, .76), (.72, .70, .66)], strength=.45)
    scan_mat("VN_GREY", "painted_concrete_02", 1.5, rough=.7, metal=.25, grime=0.25, palette=[(.40, .405, .41), (.33, .34, .35), (.44, .43, .41)], strength=.45)
    scan_mat("VN_DARKM", "painted_concrete_02", 1.2, (.42, .43, .47), rough=.6, metal=.5, grime=.35)
    scan_mat("VN_NAVY", "blue_metal_plate", 1.6, (.55, .5, .62), rough=.65, metal=.2, grime=.5)
    scan_mat("VN_STEEL", "rusty_metal_04", .7, (.95, 1.0, 1.05), rough=.5, metal=.85, grime=.1)
    scan_mat("VN_SACK", "hessian_230", .42, (.92, .82, .66), rough=.95, grime=.75, strength=.9, base=True)  # sandbags, dummies, rolled packs
    scan_mat("VN_GOLD", "concrete_wall_008", .45, (1.75, 1.18, .52), rough=.42, metal=.95, grime=.55, strength=.4)
    scan_mat("VN_STATUE", "concrete_wall_008", .6, (.62, .5, .33), rough=.42, metal=.9, grime=1.0)
    scan_mat("VN_CRIMSON", "rough_linen", .45, (.44, .042, .045), rough=.85, grime=.45, strength=.6)
    scan_mat("VN_BONE", "concrete_wall_007", 2.6, (2.0, 1.92, 1.74), grime=0.38, base=True, strength=.7)
    scan_mat("VN_TREAD", "painted_concrete_02", 2.4, (2.0, 1.9, 1.72), rough=.85, grime=0.4, strength=.5)
    scan_mat("VN_SEAT", "painted_concrete_02", .9, (1.0, 1.0, 1.0), rough=.6, grime=.3, palette=[(.07, .24, .25), (.42, .12, .06), (.48, .35, .14), (.40, .38, .32)], strength=.3)
    scan_mat("VN_SAND", "damp_sand", 2.3, (1.3, 1.2, 1.02), rough=1.0, grime=.25, strength=.9)
    scan_mat("VN_MAT", "rubber_tiles", 1.9, (2.6, 2.3, 2.0), rough=.8, grime=.6)
    cloth("VN_SAIL", [(.74, .62, .42), (.62, .22, .1), (.68, .64, .54), (.12, .33, .34), (.70, .45, .16)], .5, stripes=False)
    cloth("VN_FLAG", [(.05, .27, .30), (.52, .11, .05), (.60, .42, .12), (.10, .10, .26)], .25, stripes=False)
    glow("VN_NEON", (1.0, .30, .08), 9 * e)
    glow("VN_NEONBLUE", (.16, .62, 1.0), 6 * e)
    glow("VN_BOARD", (1.0, .52, .16), 3.2 * e)
    # The arena's feed (venue_broadcast.py), lamp by lamp; the emissive picture is the slot's own, a video can take its place.
    picture_mat("WALLSHEET", "T_WallSheet_diff.jpg", "T_WallSheet_orm.jpg", "T_WallSheet_nor.jpg", False, None, .55 * night, .35, True)
    picture_mat("ESTATESHEET", "T_EstateSheet_diff.jpg", "T_EstateSheet_orm.jpg", "T_EstateSheet_nor.jpg", False, None, .55 * night, .35, True)
    street_set.build_materials(picture_mat)
    nc_materials.build(picture_mat, glow, simple, clear_glass, advert, office_window)
    picture_mat("VN_SCREEN", "VN_Screen_col.jpg", "VN_Screen_orm.jpg", "VN_Screen_nor.jpg", False, "VN_Screen_emit.jpg", 3.0, .2, live=True)
    glow("VN_BULB", (1.0, .74, .45), 60 * night)  # lamps: venue_lamps.py
    scan_mat("VN_MIRROR", "concrete_wall_008", .8, (2.3, 2.3, 2.35), rough=.2, metal=1.0, grime=.12, strength=.06)
    clear_glass("VN_LENS")
    # The railway and its stations (venue_station.py, rail_kit.py).
    scan_mat("VN_BALLAST", "gravel_stones", 1.1, (.78, .74, .70), rough=1.0, grime=.35, strength=1.0)
    scan_mat("VN_SETT", "concrete_wall_007", .8, (.72, .70, .68), rough=.75, grime=.5, strength=.9)
    # Rooms one can go into (room_kit.py): what is wiped every evening.
    scan_mat("RM_PAINT", "painted_plaster_wall", 1.9, (1.34, 1.42, 1.34), rough=.75, grime=.05, strength=.4)
    scan_mat("RM_PLASTER", "grey_plaster_03", 2.2, (1.9, 1.64, 1.22), rough=.85, grime=.22, strength=.6)
    scan_mat("RM_WOOD", "worn_planks", 1.5, (1.05, .79, .57), rough=.68, grime=.12)
    scan_mat("VN_VENEER", "walnut_veneer", 1.3, (.95, .74, .60), rough=.42, grime=.06, strength=.35)  # polished wood that is looked after: carriages
    scan_mat("RM_FLOOR", "concrete_wall_007", 1.7, (2.0, 1.88, 1.66), rough=.38, grime=.12, strength=.3)
    scan_mat("RM_STEEL", "concrete_wall_008", .8, (1.45, 1.5, 1.55), rough=.36, metal=.9, grime=.04, strength=.25)
    scan_mat("RM_PARQUET", "worn_planks", 1.1, (1.9, 1.75, 1.5), rough=.4, grime=.03, strength=.3)
    scan_mat("RM_CONC", "concrete_wall_008", 1.9, (.95, .98, 1.18), rough=.75, grime=.3, strength=.6)
    scan_mat("RM_CLOTH", "rough_linen", .4, (.93, .64, .4), rough=.95, grime=.04, strength=.8)
    scan_mat("RM_COPPER", "concrete_wall_008", .5, (2.2, 1.25, .95), rough=.3, metal=.95, grime=.1, strength=.2)
    scan_mat("RM_COAT", "painted_plaster_wall", .9, (1.36, 1.42, 1.36), rough=.5, metal=.15, grime=.06, strength=.25)  # plate that is wiped down: the barracks' inside
    scan_mat("RM_COATGREY", "painted_plaster_wall", .9, (.62, .68, .7), rough=.5, metal=.25, grime=.08, strength=.25)
    scan_mat("RM_COATNAVY", "painted_plaster_wall", .9, (.085, .13, .22), rough=.45, metal=.2, grime=.08, strength=.25)
    picture_mat("RM_ART", "RM_Art_col.jpg", "RM_Art_orm.jpg", "RM_Art_nor.jpg", False)
    scan_mat("VN_ENAMEL", "painted_concrete_02", 1.7, (6.4, 6.1, 5.6), rough=.62, metal=.1, grime=.2, strength=.25)  # white paint that is looked after: trains, ships
    scan_mat("VN_SLAB", "concrete_pavement_02", 2.6, (.60, .66, .74), rough=.85, grime=.5, strength=.8, base=True)
    scan_mat("VN_RAIL", "concrete_wall_008", .5, (1.5, 1.52, 1.6), rough=.42, metal=.95, grime=.12, strength=.15)  # where wheels keep the steel bright
    scan_mat("VN_OIL", "dirty_concrete", .8, (.13, .11, .09), rough=.7, grime=.2, strength=.8)
    scan_mat("VN_GOLDPAINT", "painted_concrete_02", .9, (1.25, .86, .30), rough=.8, grime=.6)
    scan_mat("VN_LINE", "painted_concrete_02", 1.1, (1.5, 1.46, 1.36), rough=.8, grime=.8)
    scan_mat("VN_COPPER", "concrete_layers_02", 1.0, (.42, .72, .62), rough=.75, metal=.35, grime=.4)
    scan_mat("VN_PAPER", "concrete_wall_008", .6, (1.75, 1.65, 1.42), rough=.95, grime=.4, strength=.2)
    scan_mat("VN_GRIME", "dirty_concrete", .5, (.42, .40, .33), rough=1.0, grime=.3)
    scan_mat("VN_REDPAINT", "painted_concrete_02", 1.2, (.62, .07, .055), rough=.55, metal=.1, grime=.3, strength=.35)
    scan_mat("SHEETBOX", "painted_metal_shutter", 2.4, (1.5, 1.5, 1.5), rough=.75, metal=.15, grime=.6)
    clear_glass("VN_ROOFGLASS", (.80, .87, .85), .12)
    scan_mat("VN_BREAK", "rough_concrete", .9, (.92, .84, .74), rough=.95, grime=.2, strength=1.0)  # the raw inside of a broken casting
    ground("VN_PIT", "damp_sand", 2.3, wet * .12, "stadium_limestone_gravel_floor", dark=.5, grime=.16, mix=1.0, under=(.50, .42, .32))  # the arena's floor
    simple("DARK", (.012, .011, .01), .9)
    simple("EYE", (.01, .01, .01), .08)
    simple("CABLE", (.012, .011, .01), .6)
    simple("ROPE", (.2, .13, .07), .9)
    simple("TASSEL", (.35, .05, .02), .9)
    simple("WICKER", (.3, .16, .06), .65)
    simple("DARKWOOD", (.05, .025, .012), .5)
    simple("CERAMIC", (.4, .32, .24), .25)
    simple("NOISEGLASS", (.25, .4, .4), .15, trans=.6)
    simple("TOWERFRAME", (.12, .11, .1), .6)
    # Paint that somebody washes, a colour to each car; glass one can't see into; rubber.
    lacquer("AV_PAINT", CARS)
    # Works lorries: a colour to each, faded, and rust where it has come off.
    scan_mat("FU_PAINT", "rusty_metal_04", 1.3, (1.1, 1.08, 1.04), rough=.75, metal=.12, grime=.3, palette=LORRIES, strength=.3, worn=.6)
    simple("AV_GLASS", (.012, .016, .018), .07, metal=.2, spec=.8)
    scan_mat("AV_TYRE", "dirty_concrete", .45, (.10, .094, .085), rough=.95, grime=.12, strength=.5)  # dusty rubber
    # The bare ground of the districts that are not paved all over.
    ground("PA_LAWN", "grass_ground", 2.6, -1.2, "sparse_grass", grime=.08, tint=(.42, .74, .32))
    ground("DC_SAND", "damp_beach_sand", 3.0, wet * .5, "coral_mud_01", dark=.6, grime=.25, tint=(1.35, 1.25, 1.1))
    ground("FU_GROUND", "dirty_concrete", 4.5, wet * .3, "gravelly_sand", dark=.6, grime=.8)
    ground("GB_SOIL", "red_laterite_soil_stones", 2.8, wet * .5 - .8, "sparse_grass", dark=.6, grime=.15, tint=(1.25, 1.15, 1.05))
    ground("GB_MUD", "farm_soil", 2.4, wet * .6, "brown_mud_03", dark=.6, grime=.1, tint=(.75, .62, .5))
    scan_mat("GB_THATCH", "thatch_roof_angled", 1.4, (1.15, .95, .7), rough=1.0, grime=.3, strength=.8)
    ground("SETTS", "patterned_cobblestone", 2.6, wet * .1, dark=.45, grime=.18, tint=(2.7, 2.6, 2.45))
    scan_mat("WATER", "dirty_concrete", 5.0, (.045, .085, .08), rough=.09, grime=0, strength=.05, spec=.8)  # murky, never quite flat
