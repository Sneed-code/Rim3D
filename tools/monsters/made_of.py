"""What bodies of hard pieces are made of (pieces.py), as Blender materials: glazed china, gold, dressed stone, root and bark, leaves.
body.py bakes them, show.py and view.py show them. The paint reads where a point is on its own pot, not in the world, so a pattern runs
round a plate as a painter put it there, and stops where the plate is broken."""
import os
import sys

import bpy

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../party_line"))
from flesh import N  # noqa: E402


def own(n, scale=1.0, z=0.0):
    """The place on the pot (px, py), as a vector for textures."""
    c = n.new("ShaderNodeCombineXYZ")
    for i, k in enumerate(("px", "py")):
        n.t.links.new(n.math("MULTIPLY", n.attr("M_" + k), scale), c.inputs[i])
    n.t.links.new(n.math("ADD", n.math("MULTIPLY", n.attr("M_make"), 7.3), z), c.inputs[2])
    return c.outputs[0]


def at(n, vector, what="noise", scale=5.0, detail=4.0, rough=0.6, feature="DISTANCE_TO_EDGE"):
    old, n.at = n.at, vector
    out = n.noise(scale, detail, rough) if what == "noise" else n.cells(scale, feature)
    n.at = old
    return out


def band(n, r, a, b, soft=0.012):
    """1 between a and b."""
    return n.math("MULTIPLY", n.ramp(r, (max(0, a - soft), 0.0), (a, 1.0)), n.ramp(r, (b, 1.0), (min(1, b + soft), 0.0)))


def china():
    """Four cupboards' worth: blue on white, celadon, cream with a gold rim, brown slip. Crazed, stained in the cracks, chipped to the clay."""
    n = N("china")
    p = own(n)
    x, y = n.attr("M_px"), n.attr("M_py")
    r = n.math("SQRT", n.math("ADD", n.math("MULTIPLY", x, x), n.math("MULTIPLY", y, y)))
    r = n.math("MULTIPLY", r, 0.8)                                                       # 0.8 is the rim, so a ramp can hold it
    # the painter's blue: thin where the brush was dry
    brush = at(n, p, scale=9, detail=6, rough=0.7)
    leaf = n.ramp(at(n, p, "cells", 5.2), (0.10, 1.0), (0.13, 0.0))
    petals = n.ramp(at(n, p, "cells", 9.0, feature="F1"), (0.26, 1.0), (0.29, 0.0))
    stems = n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", at(n, p, scale=2.6, detail=2), 0.5)), (0.010, 1.0), (0.018, 0.0))
    inside = n.math("MULTIPLY", n.math("MAXIMUM", n.math("MULTIPLY", petals, n.ramp(at(n, p, scale=1.7, detail=2), (0.50, 0.0), (0.53, 1.0))), stems), n.ramp(r, (0.44, 1.0), (0.46, 0.0)))
    border = n.math("MULTIPLY", n.math("SUBTRACT", 1.0, leaf), band(n, r, 0.60, 0.74))
    lines = n.math("MAXIMUM", band(n, r, 0.485, 0.495, 0.004), n.math("MAXIMUM", band(n, r, 0.575, 0.590, 0.004), band(n, r, 0.755, 0.785, 0.004)))
    paint = n.math("MULTIPLY", n.math("MAXIMUM", inside, n.math("MAXIMUM", border, lines)), n.math("SUBTRACT", 1.0, n.attr("M_back")))
    cobalt = n.mix(brush, (0.012, 0.030, 0.150), (0.070, 0.140, 0.420))
    white = n.mix(n.noise(9, 4), (0.54, 0.545, 0.50), (0.70, 0.69, 0.635))
    blue = n.mix(paint, white, cobalt)
    make = n.attr("M_make")
    pick = lambda k: n.math("LESS_THAN", n.math("ABSOLUTE", n.math("SUBTRACT", make, k)), 0.3)
    green = n.mix(n.math("MAXIMUM", n.math("MULTIPLY", border, 0.8), n.ramp(n.noise(30, 4), (0.35, 0.6), (0.6, 0.0))), (0.33, 0.44, 0.34), (0.13, 0.225, 0.155))
    cream = n.mix(n.math("MAXIMUM", band(n, r, 0.70, 0.725, 0.004), band(n, r, 0.768, 0.80, 0.004)), n.mix(n.noise(7, 5), (0.63, 0.545, 0.40), (0.76, 0.69, 0.55)), (0.42, 0.24, 0.055))
    brown = n.mix(n.noise(22, 5, 0.7), (0.040, 0.018, 0.010), (0.150, 0.062, 0.026))
    base = n.mix(pick(1.0), blue, green)
    base = n.mix(pick(2.0), base, cream)
    base = n.mix(pick(3.0), base, brown)
    # crazing, tea in it, soot in the low places, a graze here and there
    craze = n.ramp(n.cells(95), (0.0, 1.0), (0.030, 0.0))
    base = n.mix(n.math("MULTIPLY", craze, n.ramp(n.noise(6, 4), (0.40, 0.10), (0.62, 0.75))), base, (0.200, 0.125, 0.065))
    grime = n.ramp(n.noise(15, 6, 0.72), (0.44, 0.0), (0.70, 0.80))
    base = n.mix(grime, base, (0.135, 0.100, 0.066))
    nick = n.ramp(n.noise(120, 3, 0.7), (0.665, 0.0), (0.675, 1.0))
    bare = n.math("MAXIMUM", n.ramp(n.attr("M_edge"), (0.45, 0.0), (0.55, 1.0)), n.math("MULTIPLY", nick, 0.9))
    clay = n.mix(n.noise(160, 4), (0.36, 0.235, 0.155), (0.60, 0.47, 0.35))
    clay = n.mix(n.ramp(n.noise(26, 5), (0.42, 0.0), (0.66, 0.7)), clay, (0.120, 0.075, 0.045))
    base = n.mix(bare, base, clay)
    fine = n.bump(n.noise(34, 3), 0.0010, 0.25)
    fine = n.bump(craze, 0.0002, -0.5, fine)
    fine = n.bump(n.math("MULTIPLY", bare, n.noise(300, 4, 0.7)), 0.0010, 0.7, fine)
    rough = n.math("ADD", n.math("ADD", 0.10, n.math("MULTIPLY", n.noise(20, 5), 0.10)), n.math("ADD", n.math("MULTIPLY", grime, 0.45), n.math("MULTIPLY", bare, 0.6)))
    return n.set(Base_Color=base, Roughness=rough, Normal=fine, Coat_Weight=n.math("MULTIPLY", n.math("SUBTRACT", 1.0, bare), 0.5), Coat_Roughness=0.06)


def gold():
    """A mend: lacquer laid thick, gold dust on it, worn through on the high places."""
    n = N("gold")
    worn = n.ramp(n.noise(140, 5, 0.7), (0.56, 0.0), (0.66, 0.8))
    return n.set(Base_Color=n.mix(worn, n.mix(n.noise(50, 4), (0.62, 0.36, 0.085), (0.90, 0.62, 0.21)), (0.115, 0.030, 0.016)), Metallic=n.math("SUBTRACT", 1.0, worn), Roughness=n.math("ADD", 0.20, n.math("MULTIPLY", n.noise(90, 4), 0.22)), Normal=n.bump(n.noise(170, 3), 0.0007, 0.5))


def dust():
    n = N("dust")
    return n.set(Base_Color=n.mix(n.noise(60, 5), (0.012, 0.010, 0.009), (0.055, 0.045, 0.036)), Roughness=0.95)


def height(n):
    return n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]


def up(n):
    return n.new("ShaderNodeSeparateXYZ", Vector=n.new("ShaderNodeNewGeometry").outputs["Normal"]).outputs[2]


def gate_stone():
    """Grey volcanic stone that has stood in rain for longer than there has been anybody to say how long: each block its own tone, black
    where water runs, lichen in rounds on the sunny faces, moss on the ledges, worn pale and smooth where hands and shoulders pass."""
    n = N("skin")
    tone = n.attr("M_tone")
    base = n.ramp(n.noise(2.6, 6, 0.66), (0.34, (0.105, 0.100, 0.090)), (0.50, (0.205, 0.195, 0.175)), (0.66, (0.315, 0.295, 0.255)))
    base = n.mix(0.55, base, n.mix(tone, (0.115, 0.110, 0.105), (0.330, 0.290, 0.225)))
    grain = n.noise(95, 5, 0.75)
    base = n.mix(n.ramp(grain, (0.36, 0.75), (0.52, 0.0)), base, (0.045, 0.042, 0.038))
    base = n.mix(n.ramp(n.cells(130, "F1"), (0.0, 0.55), (0.16, 0.0)), base, (0.44, 0.42, 0.37))                       # crystals in it
    runs = n.ramp(n.noise(5.5, 5, 0.62, (1.6, 1.6, 0.16)), (0.47, 0.0), (0.66, 0.85))                                  # rain runs down from the ledges
    base = n.mix(runs, base, (0.036, 0.036, 0.033))
    base = n.mix(n.math("MULTIPLY", n.ramp(n.attr("M_hollow"), (0.15, 0.0), (0.75, 0.9)), 1.0), base, (0.026, 0.024, 0.020))
    base = n.mix(n.math("MULTIPLY", n.ramp(n.attr("M_edge"), (0.25, 0.0), (0.9, 0.65)), n.noise(17, 5)), base, (0.46, 0.43, 0.37))
    blot = n.math("ADD", n.cells(4.2, "F1"), n.math("MULTIPLY", n.noise(15, 6, 0.75), 0.55))                            # rounds that have grown into one another
    where = n.noise(1.3, 3)
    lichen = n.math("MULTIPLY", n.ramp(blot, (0.46, 1.0), (0.50, 0.0)), n.ramp(where, (0.47, 0.0), (0.56, 0.9)))
    small = n.math("MULTIPLY", n.ramp(n.math("ADD", n.cells(15, "F1"), n.math("MULTIPLY", n.noise(55, 5, 0.7), 0.40)), (0.36, 0.9), (0.41, 0.0)), n.ramp(where, (0.43, 0.0), (0.58, 0.8)))
    lichen = n.math("MAXIMUM", lichen, small)
    base = n.mix(lichen, base, n.mix(n.noise(70, 5, 0.75), (0.27, 0.285, 0.215), (0.52, 0.53, 0.44)))
    rust = n.math("MULTIPLY", n.ramp(n.math("ADD", n.cells(6.5, "F1"), n.math("MULTIPLY", n.noise(26, 6, 0.75), 0.50)), (0.42, 1.0), (0.46, 0.0)), n.ramp(n.noise(2.7, 3), (0.57, 0.0), (0.62, 1.0)))
    base = n.mix(rust, base, (0.52, 0.225, 0.045))                                                                       # orange lichen, a little
    mossy = n.math("ADD", n.math("MULTIPLY", up(n), 0.70), n.math("ADD", n.math("MULTIPLY", n.noise(6.5, 6, 0.7), 0.95), n.math("MULTIPLY", n.attr("M_hollow"), 0.25)))
    mossy = n.ramp(n.math("SUBTRACT", mossy, 0.35), (0.45, 0.0), (0.66, 1.0))
    base = n.mix(mossy, base, n.ramp(n.noise(55, 5, 0.7), (0.34, (0.018, 0.030, 0.008)), (0.55, (0.060, 0.085, 0.020)), (0.70, (0.150, 0.165, 0.050))))
    worn = n.ramp(n.attr("M_worn"), (0.2, 0.0), (0.8, 0.8))
    base = n.mix(worn, base, n.mix(n.noise(12, 5), (0.27, 0.235, 0.185), (0.40, 0.355, 0.285)))
    mud = n.ramp(n.math("SUBTRACT", n.math("ADD", 0.55, n.math("MULTIPLY", n.noise(11, 6), 0.55)), n.math("MULTIPLY", height(n), 1.7)), (0.20, 0.0), (0.60, 0.9))
    base = n.mix(mud, base, (0.090, 0.062, 0.040))
    crack = n.math("MULTIPLY", n.ramp(n.math("ADD", n.cells(2.3), n.math("MULTIPLY", n.math("SUBTRACT", n.noise(9, 5), 0.5), 0.10)), (0.0, 1.0), (0.012, 0.0)), n.ramp(n.noise(1.7, 2), (0.48, 0.0), (0.54, 1.0)))
    base = n.mix(crack, base, (0.018, 0.016, 0.014))
    fine = n.bump(grain, 0.0045, 0.8)
    fine = n.bump(n.noise(26, 6, 0.7), 0.014, 0.6, fine)
    fine = n.bump(crack, 0.0120, -1.0, fine)
    fine = n.bump(lichen, 0.0022, 0.7, fine)
    fine = n.bump(n.math("MULTIPLY", mossy, n.noise(210, 4, 0.7)), 0.0100, 0.9, fine)
    rough = n.math("SUBTRACT", n.math("ADD", 0.74, n.math("MULTIPLY", grain, 0.2)), n.math("ADD", n.math("MULTIPLY", worn, 0.32), n.math("MULTIPLY", runs, 0.18)))
    return n.set(Base_Color=base, Roughness=rough, Normal=fine)


def fig_root():
    """Strangler fig: smooth pale grey skin with rings of old breathing pores, green where rain runs, pink new tips, brown where it was torn."""
    n = N("skin")
    base = n.ramp(n.noise(2.1, 5, 0.62), (0.34, (0.150, 0.125, 0.095)), (0.50, (0.270, 0.235, 0.185)), (0.66, (0.400, 0.360, 0.290)))
    base = n.mix(n.ramp(n.noise(13, 6, 0.70, (1, 1, 0.35)), (0.44, 0.0), (0.68, 0.65)), base, (0.115, 0.082, 0.056))
    pores = n.ramp(n.cells(58, "F1"), (0.10, 1.0), (0.20, 0.0))
    base = n.mix(n.math("MULTIPLY", pores, 0.8), base, (0.50, 0.41, 0.29))
    rings = n.ramp(n.noise(26, 4, 0.6, (0.45, 0.45, 1.5)), (0.36, 0.55), (0.47, 0.0))
    base = n.mix(rings, base, (0.090, 0.066, 0.046))
    green = n.ramp(n.math("ADD", n.math("MULTIPLY", up(n), 0.25), n.noise(4.6, 6, 0.70)), (0.50, 0.0), (0.72, 0.85))
    base = n.mix(green, base, n.ramp(n.noise(46, 4), (0.35, (0.030, 0.048, 0.013)), (0.66, (0.120, 0.150, 0.042))))
    lichen = n.math("MULTIPLY", n.ramp(n.math("ADD", n.cells(7.5, "F1"), n.math("MULTIPLY", n.noise(28, 6, 0.75), 0.50)), (0.42, 0.85), (0.47, 0.0)), n.ramp(n.noise(1.9, 3), (0.47, 0.0), (0.56, 0.9)))
    base = n.mix(lichen, base, n.mix(n.noise(70, 5, 0.75), (0.235, 0.250, 0.185), (0.46, 0.475, 0.385)))
    base = n.mix(n.ramp(n.attr("M_inner"), (0.2, 0.0), (0.8, 0.85)), base, (0.034, 0.024, 0.017))
    base = n.mix(n.ramp(n.attr("M_torn"), (0.3, 0.0), (0.7, 0.95)), base, n.ramp(n.noise(70, 5, 0.6, (1, 1, 0.12)), (0.35, (0.28, 0.150, 0.070)), (0.62, (0.62, 0.440, 0.260))))
    base = n.mix(n.ramp(n.attr("M_tip"), (0.3, 0.0), (0.9, 0.85)), base, (0.46, 0.235, 0.150))
    mud = n.ramp(n.math("SUBTRACT", n.math("ADD", 0.60, n.math("MULTIPLY", n.noise(12, 6), 0.55)), n.math("MULTIPLY", height(n), 1.9)), (0.20, 0.0), (0.62, 0.92))
    base = n.mix(mud, base, (0.062, 0.041, 0.026))
    fine = n.bump(n.noise(150, 5, 0.7, (1, 1, 0.30)), 0.0022, 0.7)
    fine = n.bump(pores, 0.0022, 0.7, fine)
    fine = n.bump(rings, 0.0040, -0.5, fine)
    fine = n.bump(n.noise(24, 5, 0.66, (1, 1, 0.30)), 0.013, 0.55, fine)
    return n.set(Base_Color=base, Roughness=n.math("ADD", 0.58, n.math("MULTIPLY", n.noise(44, 4), 0.28)), Normal=fine)


def leaf():
    """px across from the midrib, py along; make: how old it is (0 new, 1 yellowing)."""
    n = N("leaf")
    x, y, old = n.attr("M_px"), n.attr("M_py"), n.attr("M_make")
    base = n.mix(n.noise(3.5, 3), (0.022, 0.058, 0.012), (0.070, 0.135, 0.028))
    base = n.mix(n.ramp(old, (0.72, 0.0), (0.95, 1.0)), base, n.mix(n.noise(30, 4), (0.42, 0.27, 0.035), (0.25, 0.115, 0.030)))
    rib = n.ramp(n.math("ABSOLUTE", x), (0.02, 1.0), (0.09, 0.0))
    side = n.math("ABSOLUTE", n.math("SUBTRACT", n.math("FRACT", n.math("SUBTRACT", n.math("MULTIPLY", y, 9.0), n.math("MULTIPLY", n.math("ABSOLUTE", x), 2.6))), 0.5))
    side = n.ramp(side, (0.03, 0.6), (0.09, 0.0))
    base = n.mix(n.math("MAXIMUM", rib, side), base, (0.21, 0.27, 0.085))
    base = n.mix(n.ramp(n.noise(75, 4, 0.7), (0.63, 0.0), (0.68, 0.9)), base, (0.100, 0.052, 0.022))
    return n.set(Base_Color=base, Roughness=0.36, Subsurface_Weight=0.15, Subsurface_Scale=0.01, Subsurface_Radius=(0.3, 0.8, 0.1), Coat_Weight=0.35, Coat_Roughness=0.25, Normal=n.bump(n.math("MAXIMUM", rib, side), 0.0012, 0.6))


def fig():
    n = N("fig")
    return n.set(Base_Color=n.mix(n.ramp(n.noise(26, 4), (0.42, 0.0), (0.58, 1.0)), (0.155, 0.030, 0.050), (0.42, 0.20, 0.062)), Roughness=0.42, Normal=n.bump(n.cells(210, "F1"), 0.0008, 0.5), Coat_Weight=0.3)


def old_wood():
    """A kitchen chair, painted once."""
    n = N("wood")
    grain = n.noise(30, 5, 0.65, (1, 1, 0.08))
    base = n.ramp(grain, (0.34, (0.070, 0.048, 0.032)), (0.62, (0.265, 0.205, 0.145)))
    paint = n.ramp(n.noise(16, 6, 0.75), (0.47, 0.0), (0.52, 1.0))
    base = n.mix(paint, base, n.mix(n.noise(40, 4), (0.060, 0.155, 0.165), (0.130, 0.260, 0.255)))
    return n.set(Base_Color=base, Roughness=0.78, Normal=n.bump(paint, 0.0008, 0.8, n.bump(grain, 0.0015, 0.7)))


def bronze():
    """Green all over except where it rubs."""
    n = N("bronze")
    old = n.ramp(n.noise(24, 6, 0.72), (0.42, 1.0), (0.60, 0.0))
    base = n.mix(old, n.mix(n.noise(50, 4), (0.20, 0.110, 0.045), (0.36, 0.215, 0.085)), n.mix(n.noise(80, 5), (0.050, 0.150, 0.115), (0.170, 0.330, 0.250)))
    return n.set(Base_Color=base, Metallic=n.math("SUBTRACT", 1.0, n.math("MULTIPLY", old, 0.9)), Roughness=n.math("ADD", 0.34, n.math("MULTIPLY", old, 0.5)), Normal=n.bump(n.noise(130, 5, 0.7), 0.0012, 0.7))


def rootlet():
    n = N("rootlet")
    return n.set(Base_Color=n.mix(n.noise(40, 5, 0.7), (0.045, 0.030, 0.020), (0.200, 0.140, 0.092)), Roughness=0.85, Normal=n.bump(n.noise(170, 4), 0.0012, 0.7))


SKIN = {"Tollgate": gate_stone, "WidowFig": fig_root}
HARD = {"china": china, "gold": gold, "dust": dust, "leaf": leaf, "fig": fig, "wood": old_wood, "bronze": bronze, "rootlet": rootlet}
WHO = ("Clatter", "WidowFig", "Tollgate")
