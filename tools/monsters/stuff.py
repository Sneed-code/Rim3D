"""What golems, gargoyles, walking trees and elementals are made of, as Blender materials: photo scans laid at their real size, then what weather and use did.
body.py bakes them, show_golems.py shows them. SCANS (environment): folder with t/<scan>_Diffuse|nor_gl|arm|Disp.jpg from Poly Haven (CC0)."""
import os

import bpy

import made_of
from flesh import N

SCANS = os.environ.get("SCANS", "/root/work/scans")


class S(N):
    def tex(self, scan, part, tile, at=None, turn=None):
        i = self.t.nodes.new("ShaderNodeTexImage")
        i.image = bpy.data.images.load(f"{SCANS}/t/{scan}_{part}.jpg", check_existing=True)
        if part != "Diffuse":
            i.image.colorspace_settings.name = "Non-Color"
        m = self.new("ShaderNodeMapping", Vector=self.at if at is None else at, Scale=(1 / tile,) * 3)
        if turn:
            m.inputs["Rotation"].default_value = turn
        if at is None:
            i.projection, i.projection_blend = "BOX", 0.25
        self.t.links.new(m.outputs[0], i.inputs[0])
        return i.outputs[0]

    def grey(self, c):
        return self.new("ShaderNodeRGBToBW", Color=c).outputs[0]

    def tone(self, c, hue=0.5, sat=1.0, val=1.0):
        return self.new("ShaderNodeHueSaturation", Color=c, Hue=hue, Saturation=sat, Value=val).outputs[0]

    def times(self, c, k):
        return self.mix(1.0, c, k, "MULTIPLY")

    def nook(self, far=0.08):
        """1 deep in a joint, 0 out in the open."""
        a = self.t.nodes.new("ShaderNodeAmbientOcclusion")
        a.samples, a.inputs["Distance"].default_value = 8, far
        return self.math("SUBTRACT", 1.0, a.outputs["AO"])

    def up(self):
        return self.new("ShaderNodeSeparateXYZ", Vector=self.new("ShaderNodeNewGeometry").outputs["Normal"]).outputs[2]

    def high(self):
        return self.new("ShaderNodeSeparateXYZ", Vector=self.at).outputs[2]

    def each(self, k=1.0):
        """Another place on the scan for every piece, so no two neighbours are cut from the same spot."""
        c = self.new("ShaderNodeCombineXYZ")
        for i, q in enumerate((3.7, 9.1, 5.3)):
            self.t.links.new(self.math("MULTIPLY", self.attr("M_make"), q * k), c.inputs[i])
        a = self.t.nodes.new("ShaderNodeVectorMath")
        self.t.links.new(self.at, a.inputs[0]), self.t.links.new(c.outputs[0], a.inputs[1])
        self.at = a.outputs[0]

    def mud(self, base, tall=0.35, col=(0.075, 0.050, 0.032)):
        h = self.math("SUBTRACT", self.math("ADD", 0.45, self.math("MULTIPLY", self.noise(9, 6, 0.65), 0.6)), self.math("MULTIPLY", self.high(), 1 / tall * 0.55))
        k = self.ramp(h, (0.25, 0.0), (0.60, 0.9))
        return self.mix(k, base, col), k


def field_stone():
    """Granite off a hill: lichen on it, moss where two stones meet and water stands, clean where they grind."""
    n = S("rock")
    here, world = n.at, n.at
    n.each()
    a, b = n.tex("mossy_rock", "Diffuse", 1.3), n.tex("rock_surface", "Diffuse", 0.9)
    b = n.tone(b, sat=0.30, val=1.35)
    k = n.ramp(n.noise(2.3, 5, 0.65), (0.42, 0.0), (0.58, 1.0))
    base = n.mix(k, n.tone(a, sat=0.75, val=1.05), b)
    base = n.times(base, n.ramp(n.attr("M_make"), (0.0, (0.72, 0.70, 0.68)), (0.5, (1.0, 0.98, 0.94)), (1.0, (1.18, 1.12, 1.02))))
    n.at = here
    nook = n.nook(0.12)
    moss = n.ramp(n.math("ADD", n.math("ADD", n.math("MULTIPLY", n.up(), 0.22), n.math("MULTIPLY", nook, 0.55)), n.math("MULTIPLY", n.noise(5, 6, 0.7), 0.60)), (0.56, 0.0), (0.68, 1.0))
    green = n.ramp(n.noise(70, 5, 0.75), (0.32, (0.020, 0.034, 0.008)), (0.55, (0.075, 0.105, 0.022)), (0.75, (0.19, 0.21, 0.06)))
    base = n.mix(moss, base, green)
    base = n.mix(n.ramp(n.attr("M_edge"), (0.55, 0.0), (1.0, 0.35)), base, (0.42, 0.40, 0.37))
    base, _ = n.mud(base, 0.45)
    n.at = world
    fine = n.bump(n.tex("mossy_rock", "Disp", 1.3), 0.030, 0.9)
    fine = n.bump(n.noise(110, 5, 0.7), 0.004, 0.5, fine)
    fine = n.bump(n.math("MULTIPLY", moss, n.noise(160, 4, 0.8)), 0.018, 0.9, fine)
    return n.set(Base_Color=base, Roughness=n.math("ADD", 0.72, n.math("MULTIPLY", moss, 0.2)), Normal=fine)


def limestone():
    """White where rain washes it, a black crust where it never does, orange lichen on what faces the sky; broken places are the colour of cream."""
    n = S("skin")
    a = n.tone(n.tex("sandstone_cracks", "Diffuse", 0.9), sat=0.35, val=0.62)
    b = n.tone(n.tex("rock_face_03", "Diffuse", 1.1), sat=0.35, val=1.15)
    base = n.mix(n.ramp(n.noise(3.1, 6, 0.7), (0.42, 0.0), (0.60, 0.8)), a, b)
    nook, up = n.nook(0.10), n.up()
    crust = n.ramp(n.math("ADD", n.math("SUBTRACT", n.math("MULTIPLY", nook, 0.75), n.math("MULTIPLY", up, 0.24)), n.math("MULTIPLY", n.noise(7, 7, 0.72), 0.75)), (0.50, 0.0), (0.72, 0.96))
    base = n.mix(crust, base, n.mix(n.noise(60, 5, 0.7), (0.014, 0.013, 0.012), (0.075, 0.070, 0.062)))
    streak = n.math("MULTIPLY", n.ramp(n.noise(11, 5, 0.6, (1.6, 1.6, 0.10)), (0.50, 0.0), (0.62, 0.75)), n.ramp(up, (0.15, 1.0), (0.6, 0.0)))
    base = n.mix(streak, base, (0.045, 0.042, 0.036))
    lich = n.math("MULTIPLY", n.ramp(n.math("ADD", n.cells(13, "F1"), n.math("MULTIPLY", n.noise(36, 6, 0.75), 0.5)), (0.40, 0.9), (0.46, 0.0)), n.ramp(n.math("ADD", n.math("MULTIPLY", up, 0.3), n.noise(2.6, 3)), (0.55, 0.0), (0.68, 1.0)))
    base = n.mix(lich, base, n.mix(n.ramp(n.noise(1.7, 2), (0.45, 0.0), (0.55, 1.0)), (0.40, 0.205, 0.030), (0.40, 0.43, 0.33)))
    wet = n.math("MAXIMUM", n.attr("M_runs"), n.math("MULTIPLY", n.attr("M_mouth"), 0.7))
    base = n.mix(n.math("MULTIPLY", wet, 0.85), base, n.mix(n.noise(40, 5), (0.012, 0.022, 0.008), (0.055, 0.075, 0.024)))
    base = n.mix(n.ramp(n.attr("M_fresh"), (0.35, 0.0), (0.6, 0.95)), base, n.mix(n.noise(90, 5), (0.44, 0.37, 0.27), (0.70, 0.62, 0.49)))
    fine = n.bump(n.tex("sandstone_cracks", "Disp", 0.9), 0.020, 0.9)
    fine = n.bump(n.noise(75, 6, 0.75), 0.006, 0.75, fine)
    fine = n.bump(n.ramp(n.cells(48, "F1"), (0.05, 0.0), (0.25, 1.0)), 0.004, 0.55, fine)
    return n.set(Base_Color=base, Roughness=n.math("SUBTRACT", 0.86, n.math("MULTIPLY", wet, 0.60)), Normal=fine)


def clay():
    """River clay with straw and grit in it: dark and shining where it bends, pale and split where it has stood in the sun."""
    n = S("skin")
    a = n.tone(n.tex("clay_floor_001", "Diffuse", 0.8), hue=0.51, sat=0.55, val=1.15)
    b = n.tone(n.tex("mud_cracked_dry_03", "Diffuse", 0.75), hue=0.51, sat=0.45, val=0.95)
    dry = n.ramp(n.math("SUBTRACT", n.math("ADD", n.noise(1.9, 5, 0.65), n.math("MULTIPLY", n.up(), 0.10)), n.math("MULTIPLY", n.attr("M_wet"), 0.65)), (0.44, 0.0), (0.56, 1.0))
    base = n.mix(dry, n.times(a, (0.66, 0.64, 0.60)), b)
    base = n.mix(n.ramp(n.noise(5, 6, 0.7), (0.46, 0.0), (0.72, 0.7)), base, n.mix(n.noise(3, 3), (0.155, 0.098, 0.058), (0.135, 0.128, 0.112)))
    wet = n.math("SUBTRACT", 1.0, dry)
    base = n.mix(n.math("MULTIPLY", n.nook(0.10), 0.8), base, (0.040, 0.024, 0.016))
    straw = n.math("MULTIPLY", n.ramp(n.noise(40, 2, 0.5, (1, 0.12, 0.5)), (0.71, 0.0), (0.73, 1.0)), 0.45)
    base = n.mix(straw, base, (0.42, 0.31, 0.13))
    base = n.mix(n.ramp(n.attr("M_deep"), (0.3, 0.0), (0.8, 0.95)), base, (0.010, 0.007, 0.006))
    base, _ = n.mud(base, 0.25)
    crack = n.tex("mud_cracked_dry_03", "Disp", 0.75)
    fine = n.bump(n.math("MULTIPLY", dry, crack), 0.030, 1.0)
    fine = n.bump(n.tex("clay_floor_001", "Disp", 0.8), 0.012, 0.8, fine)
    fine = n.bump(n.noise(34, 5, 0.65, (1, 1, 0.45)), 0.005, 0.5, fine)
    fine = n.bump(n.ramp(n.cells(120, "F1"), (0.05, 1.0), (0.12, 0.0)), 0.003, 0.5, fine)
    return n.set(Base_Color=base, Roughness=n.math("SUBTRACT", 0.90, n.math("MULTIPLY", wet, n.math("ADD", 0.14, n.math("MULTIPLY", n.noise(16, 6, 0.7), 0.44)))), Normal=fine, Coat_Weight=n.math("MULTIPLY", n.attr("M_wet"), 0.12), Coat_Roughness=0.35)


def bark():
    n = S("skin")
    a = n.tone(n.tex("tree_bark_03", "Diffuse", 1.25), sat=0.62, val=0.62)
    b = n.tone(n.tex("jolcham_oak_bark_01", "Diffuse", 1.5), sat=0.8, val=0.72)
    c = n.tone(n.tex("bark_platanus", "Diffuse", 1.0), sat=0.9, val=0.8)
    base = n.mix(n.ramp(n.noise(1.3, 5, 0.6), (0.40, 0.0), (0.58, 1.0)), a, b)
    base = n.mix(n.ramp(n.noise(1.1, 4, 0.6, (1, 1, 1.4)), (0.50, 0.0), (0.62, 0.9)), base, c)
    nook = n.nook(0.14)
    base = n.mix(n.ramp(n.math("ADD", nook, n.math("MULTIPLY", n.attr("M_deepbark"), 0.8)), (0.25, 0.0), (0.85, 0.92)), base, (0.020, 0.014, 0.010))
    moss = n.ramp(n.math("ADD", n.math("MULTIPLY", n.up(), 0.35), n.math("MULTIPLY", n.noise(3.4, 6, 0.7), 0.95)), (0.56, 0.0), (0.68, 1.0))
    base = n.mix(moss, base, n.ramp(n.noise(75, 5, 0.75), (0.32, (0.018, 0.032, 0.007)), (0.56, (0.070, 0.105, 0.020)), (0.76, (0.20, 0.23, 0.06))))
    base = n.mix(n.ramp(n.attr("M_hollow"), (0.2, 0.0), (0.7, 0.97)), base, n.mix(n.noise(20, 5), (0.006, 0.004, 0.003), (0.040, 0.021, 0.011)))
    base = n.mix(n.ramp(n.attr("M_torn"), (0.3, 0.0), (0.6, 0.95)), base, n.ramp(n.noise(30, 5, 0.6, (1, 1, 0.08)), (0.34, (0.22, 0.13, 0.065)), (0.62, (0.56, 0.42, 0.26))))
    base, _ = n.mud(base, 0.5, (0.050, 0.034, 0.022))
    fine = n.bump(n.tex("tree_bark_03", "Disp", 1.25), 0.045, 1.0)
    fine = n.bump(n.noise(60, 6, 0.7, (1, 1, 0.35)), 0.006, 0.6, fine)
    fine = n.bump(n.math("MULTIPLY", moss, n.noise(150, 4, 0.8)), 0.020, 0.9, fine)
    return n.set(Base_Color=base, Roughness=0.86, Normal=fine)


def board(kind):
    """Old oak: `stave` px across it, py along; `timber` px metres along, py round it. Grain runs with the piece, ends show their rings."""
    n = S(kind)
    x, y = n.attr("M_px"), n.attr("M_py")
    c = n.new("ShaderNodeCombineXYZ")
    plank = n.math("FLOOR", n.math("MULTIPLY", n.attr("M_make"), 8.99))
    over = x if kind == "stave" else n.math("PINGPONG", n.math("MULTIPLY", y, 4), 1.0)
    along = n.math("MULTIPLY", y, 0.6) if kind == "stave" else n.math("MULTIPLY", x, 0.5)
    n.t.links.new(n.math("DIVIDE", n.math("ADD", plank, n.math("ADD", 0.10, n.math("MULTIPLY", over, 0.80))), 9.0), c.inputs[0])
    n.t.links.new(n.math("ADD", along, n.math("MULTIPLY", n.attr("M_make"), 7.7)), c.inputs[1])
    at = c.outputs[0]
    base = n.tone(n.tex("weathered_planks", "Diffuse", 1.0, at), sat=1.05, val=1.75)
    grey = n.ramp(n.math("ADD", n.math("MULTIPLY", n.up(), 0.25), n.noise(3, 5, 0.65)), (0.42, 0.0), (0.66, 0.75))
    base = n.mix(grey, base, n.tone(n.tex("weathered_planks", "Diffuse", 1.0, at), sat=0.18, val=2.5))
    base = n.times(base, n.ramp(n.attr("M_make"), (0.0, (0.62, 0.56, 0.50)), (0.5, (1.0, 0.95, 0.88)), (1.0, (1.28, 1.18, 1.05))))
    nook = n.nook(0.07)
    if kind == "stave":                                       # wine got out at every seam for forty years
        base = n.mix(n.ramp(n.math("ADD", n.math("MULTIPLY", nook, 0.8), n.math("MULTIPLY", n.noise(6, 6, 0.7, (1, 1, 0.3)), 0.7)), (0.50, 0.0), (0.80, 0.85)), base, (0.060, 0.014, 0.018))
    base = n.mix(n.math("MULTIPLY", nook, 0.75), base, (0.022, 0.014, 0.010))
    base = n.mix(n.ramp(n.attr("M_edge"), (0.5, 0.0), (0.9, 0.45)), base, (0.30, 0.215, 0.13))
    green = n.ramp(n.math("ADD", n.math("MULTIPLY", n.up(), 0.2), n.math("MULTIPLY", n.noise(4.4, 6, 0.72), 0.9)), (0.58, 0.0), (0.70, 0.8))
    base = n.mix(green, base, n.mix(n.noise(80, 4), (0.030, 0.045, 0.014), (0.110, 0.135, 0.050)))
    base, _ = n.mud(base, 0.3)
    fine = n.bump(n.tex("weathered_planks", "Disp", 1.0, at), 0.010, 1.0)
    fine = n.bump(n.noise(90, 4, 0.7), 0.002, 0.5, fine)
    return n.set(Base_Color=base, Roughness=n.math("SUBTRACT", 0.84, n.math("MULTIPLY", nook, 0.2)), Normal=fine)


def iron(name="iron", hot=True):
    """Boiler plate: mill scale and soot, rust from every rivet and seam down, bare where it rubs, blued and straw-coloured round the fire."""
    n = S(name)
    here = n.at
    n.each(0.7)
    scan = n.tex("rusty_metal_04", "Diffuse", 0.9)
    lum = n.grey(scan)
    n.at = here
    base = n.mix(n.noise(7, 6, 0.7), (0.020, 0.019, 0.020), (0.085, 0.080, 0.078))
    nook = n.nook(0.05)
    run = n.noise(14, 5, 0.6, (1.3, 1.3, 0.13))
    rust = n.ramp(n.math("ADD", n.math("ADD", n.math("MULTIPLY", nook, 0.55), n.math("MULTIPLY", run, 0.55)), n.math("MULTIPLY", n.noise(2.2, 5, 0.6), 0.35)), (0.52, 0.0), (0.74, 1.0))
    base = n.mix(rust, base, n.times(n.tone(scan, sat=1.25, val=1.15), (1.0, 0.72, 0.55)))
    rub = n.math("MULTIPLY", n.ramp(n.attr("M_edge"), (0.4, 0.0), (0.8, 1.0)), n.ramp(n.noise(26, 5), (0.42, 0.0), (0.58, 0.8)))
    base = n.mix(rub, base, (0.36, 0.34, 0.32))
    base = n.mix(n.ramp(n.noise(4, 5, 0.65), (0.56, 0.0), (0.74, 0.5)), base, (0.26, 0.25, 0.235))                          # ash
    if hot:
        o = n.new("ShaderNodeVectorMath", Vector=n.at)
        o.operation, o.inputs[1].default_value = "DISTANCE", (0, -0.30, 1.90)
        k = n.ramp(n.math("DIVIDE", o.outputs["Value"], 1.0), (0.10, 0.85), (0.46, 0.0))
        base = n.mix(n.math("MULTIPLY", k, n.math("SUBTRACT", 1.0, rust)), base, n.ramp(n.noise(5, 3), (0.38, (0.050, 0.065, 0.14)), (0.52, (0.16, 0.07, 0.09)), (0.66, (0.30, 0.19, 0.07))))
    base, _ = n.mud(base, 0.22)
    fine = n.bump(n.tex("rusty_metal_04", "Disp", 0.9), 0.004, 0.8)
    fine = n.bump(n.noise(9, 3), 0.010, 0.45, fine)
    fine = n.bump(n.math("MULTIPLY", rust, n.noise(130, 5, 0.75)), 0.004, 0.8, fine)
    return n.set(Base_Color=base, Metallic=n.math("MULTIPLY", n.math("SUBTRACT", 1.0, rust), 0.85), Roughness=n.math("ADD", 0.42, n.math("ADD", n.math("MULTIPLY", rust, 0.42), n.math("MULTIPLY", n.noise(30, 4), 0.14))), Normal=fine)


def fire_colour(n, heat):
    """What colour a hot thing is: heat 0 to 1."""
    return n.ramp(heat, (0.0, (0.0, 0.0, 0.0)), (0.25, (0.10, 0.004, 0.0)), (0.50, (0.70, 0.055, 0.003)), (0.75, (1.0, 0.26, 0.025)), (1.0, (1.0, 0.62, 0.20)))


def coal():
    n = S("coal")
    heat = n.math("SUBTRACT", n.math("ADD", n.math("MULTIPLY", n.nook(0.10), 0.95), n.math("MULTIPLY", n.attr("M_heat"), 0.45)), n.math("MULTIPLY", n.noise(26, 5, 0.7), 0.50))
    ash = n.ramp(n.noise(40, 5, 0.7), (0.45, 0.0), (0.65, 0.6))
    return n.set(Base_Color=n.mix(ash, (0.012, 0.011, 0.010), (0.30, 0.28, 0.26)), Roughness=0.9, Emission_Color=fire_colour(n, heat), Emission_Strength=9.0, Normal=n.bump(n.noise(60, 5), 0.01, 0.8))


def slag():
    """Clinker: black glass and grey foam. The side that lies in the fire glows, and so does every crack that goes through."""
    n = S("slag")
    here = n.at
    n.each()
    scan = n.tone(n.tex("dark_rock", "Diffuse", 0.6), sat=0.6, val=0.85)
    lum = n.tex("rock_face_03", "Disp", 0.55)
    crack = n.math("MULTIPLY", n.ramp(n.cells(6.5), (0.0, 1.0), (0.030, 0.0)), n.ramp(n.noise(4.5, 3), (0.46, 0.0), (0.60, 1.0)))
    n.at = here
    base = n.mix(n.ramp(n.noise(8, 6, 0.7), (0.45, 0.0), (0.65, 0.7)), scan, (0.105, 0.095, 0.088))
    hot = n.attr("M_hot")
    heat = n.math("ADD", n.math("MULTIPLY", n.ramp(hot, (0.55, 0.0), (1.0, 0.8)), n.math("ADD", 0.10, n.math("MULTIPLY", n.noise(12, 5, 0.7), 1.0))), n.math("MULTIPLY", crack, n.math("ADD", 0.22, n.math("MULTIPLY", n.noise(3, 3), 0.75))))
    foam = n.ramp(n.cells(46, "F1"), (0.10, 0.0), (0.45, 1.0))
    fine = n.bump(lum, 0.030, 1.0)
    fine = n.bump(foam, 0.008, 0.8, fine)
    fine = n.bump(crack, 0.012, -0.8, fine)
    return n.set(Base_Color=base, Roughness=n.ramp(n.noise(6, 4), (0.42, 0.28), (0.60, 0.85)), Emission_Color=fire_colour(n, heat), Emission_Strength=2.6, Normal=fine)


def ice():
    """Glacier ice: blue where it is thick and clear, white where air and frost are in it, streaks of the mountain's own grit."""
    n = S("ice")
    here = n.at
    n.each()
    clear = n.ramp(n.noise(2.4, 5, 0.6), (0.40, 1.0), (0.60, 0.0))
    veins = n.math("MULTIPLY", n.ramp(n.cells(2.2), (0.0, 1.0), (0.018, 0.0)), n.ramp(n.noise(3, 4), (0.48, 0.0), (0.62, 0.8)))          # a few frozen cracks, not a net
    rime = n.ramp(n.noise(48, 6, 0.75), (0.45, 0.0), (0.60, 1.0))
    lum = n.tex("rock_face_03", "Disp", 0.9)
    band = n.ramp(n.noise(5, 5, 0.65, (0.3, 0.3, 2.4)), (0.58, 0.0), (0.68, 0.9))
    n.at = here
    top = n.ramp(n.math("ADD", n.math("MULTIPLY", n.up(), 0.40), n.math("MULTIPLY", n.noise(6, 6, 0.7), 0.6)), (0.46, 0.0), (0.66, 1.0))
    base = n.mix(clear, (0.40, 0.55, 0.61), (0.040, 0.135, 0.190))
    base = n.mix(n.math("MULTIPLY", veins, 0.7), base, (0.80, 0.90, 0.94))
    base = n.mix(n.math("MAXIMUM", top, n.math("MULTIPLY", n.math("MULTIPLY", rime, n.math("SUBTRACT", 1.0, clear)), 0.5)), base, (0.84, 0.89, 0.92))
    base = n.mix(n.ramp(n.attr("M_edge"), (0.5, 0.0), (1.0, 0.6)), base, (0.78, 0.90, 0.95))
    base = n.mix(n.math("MULTIPLY", band, n.math("SUBTRACT", 1.0, top)), base, (0.085, 0.075, 0.062))
    fine = n.bump(lum, 0.022, 0.6)
    fine = n.bump(n.noise(17, 3), 0.012, 0.5, fine)
    fine = n.bump(n.math("MULTIPLY", top, n.noise(170, 4, 0.8)), 0.006, 0.8, fine)
    rough = n.math("ADD", 0.09, n.math("ADD", n.math("MULTIPLY", top, 0.55), n.math("MULTIPLY", n.noise(20, 5), 0.16)))
    n.p.subsurface_method = "RANDOM_WALK"
    return n.set(Base_Color=base, Roughness=rough, Normal=fine, Subsurface_Weight=0.7, Subsurface_Radius=(0.12, 0.55, 1.0), Subsurface_Scale=0.10, Coat_Weight=0.5, Coat_Roughness=0.05, IOR=1.31)


def sand_glass():
    """Fulgurite: sand on the outside, melted on; dark glass where it broke; and what still runs inside shows through."""
    n = S("glass")
    sand = n.mix(n.noise(120, 5, 0.7), (0.105, 0.080, 0.055), (0.34, 0.27, 0.185))
    glass = n.mix(n.noise(16, 4), (0.030, 0.036, 0.034), (0.16, 0.185, 0.165))
    k = n.ramp(n.noise(13, 6, 0.72), (0.40, 0.0), (0.56, 1.0))
    base = n.mix(k, glass, sand)
    base = n.mix(n.math("MULTIPLY", n.nook(0.05), 0.6), base, (0.035, 0.028, 0.022))
    lit = n.math("MULTIPLY", n.math("SUBTRACT", 1.0, k), n.ramp(n.noise(4.5, 4, 0.7), (0.44, 0.0), (0.68, 1.0)))
    fine = n.bump(n.math("MULTIPLY", k, n.noise(230, 4, 0.8)), 0.005, 0.9)
    fine = n.bump(n.noise(38, 5, 0.7), 0.008, 0.8, fine)
    return n.set(Base_Color=base, Roughness=n.math("ADD", 0.10, n.math("MULTIPLY", k, 0.80)), Normal=fine, Coat_Weight=n.math("MULTIPLY", n.math("SUBTRACT", 1.0, k), 0.7), Coat_Roughness=0.05, Emission_Color=(0.34, 0.50, 1.0, 1), Emission_Strength=n.math("MULTIPLY", lit, 0.9))


def glow(name, col, power):
    n = S(name)
    return n.set(Base_Color=(*col, 1), Emission_Color=(*col, 1), Emission_Strength=power, Roughness=0.3)


def rope():
    n = S("rope")
    return n.set(Base_Color=n.mix(n.noise(60, 5, 0.7), (0.10, 0.070, 0.040), (0.36, 0.27, 0.16)), Roughness=0.95, Normal=n.bump(n.noise(160, 3, 0.7), 0.004, 0.9))


def fungus():
    n = S("fungus")
    r = n.attr("M_px")
    rings = n.math("FRACT", n.math("MULTIPLY", n.math("ADD", r, n.math("MULTIPLY", n.noise(20, 3), 0.10)), 5.0))
    base = n.mix(rings, n.ramp(r, (0.2, (0.115, 0.058, 0.026)), (0.75, (0.30, 0.155, 0.060))), (0.40, 0.27, 0.14))
    base = n.mix(n.ramp(r, (0.90, 0.0), (0.99, 0.95)), base, (0.72, 0.62, 0.45))
    return n.set(Base_Color=base, Roughness=0.62, Normal=n.bump(rings, 0.004, 0.5, n.bump(n.noise(70, 5), 0.004, 0.6)))


def beard():
    n = S("beard")
    return n.set(Base_Color=n.mix(n.noise(30, 5, 0.7), (0.105, 0.125, 0.060), (0.33, 0.36, 0.22)), Roughness=0.95)


def resin():
    n = S("resin")
    return n.set(Base_Color=(0.75, 0.24, 0.02, 1), Roughness=0.06, Subsurface_Weight=0.5, Subsurface_Scale=0.02, Coat_Weight=1.0, Emission_Color=(1.0, 0.30, 0.02, 1), Emission_Strength=0.6)


SKIN = {"Slip": clay, "Gutterfiend": limestone, "OldGrowth": bark}
HARD = {"rock": field_stone, "stave": lambda: board("stave"), "timber": lambda: board("timber"), "hoop": lambda: iron("hoop", False), "iron": iron, "coal": coal, "slag": slag, "ice": ice, "glass": sand_glass, "rope": rope, "fungus": fungus, "beard": beard,
        "resin": resin, "leaf": made_of.leaf, "brass": made_of.bronze, "spark": lambda: glow("spark", (0.45, 0.62, 1.0), 9.0), "nail": limestone, "tooth": limestone}
EYE = {"Tor": lambda: glow("eye", (1.0, 0.55, 0.16), 0.8), "Hogshead": lambda: glow("eye", (0.9, 0.16, 0.05), 1.5), "Calving": lambda: glow("eye", (0.55, 0.85, 1.0), 3.0)}
WHO = ("Tor", "Firebox", "Hogshead", "Slip", "Gutterfiend", "OldGrowth", "Slagheart", "Calving", "Fulgurite")


def made(who, kind):
    return EYE[who]() if kind == "eye" else OWN.get(who, HARD).get(kind, HARD.get(kind))()


# The finished paints of each pair, over the first ones above. Two of them may each have a lead of their own.
import paint_j1  # noqa: E402
import paint_j2  # noqa: E402
import paint_j3  # noqa: E402
import paint_j4  # noqa: E402
OWN = {}
for paint, whose in ((paint_j1, ("Slip", "Calving")), (paint_j2, ("Gutterfiend", "Slagheart")), (paint_j3, ("Firebox", "Fulgurite")), (paint_j4, ("Tor", "Hogshead", "OldGrowth"))):
    SKIN.update(paint.SKIN), EYE.update(paint.EYE), OWN.update(dict.fromkeys(whose, paint.HARD))
