"""What the troll, the lich, the armoured dead and the wraith are made of (docs/design/troll.md, undead.md), as Blender materials like look.py's."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../party_line"))
from flesh import N  # noqa: E402
from look import eye as _eye, finish, hard as _hard  # noqa: E402

import look as _all  # noqa: E402

dim = lambda c, k: tuple(min(1.0, q * k) for q in c)
#            dark hide            its usual colour        pale, thin skin          raw skin               what grows on it (colour, how much)
TROLL = {"moor": ((0.030, 0.031, 0.020), (0.110, 0.104, 0.058), (0.270, 0.205, 0.125), (0.270, 0.080, 0.050), ((0.085, 0.110, 0.030), 0.55)),
         "bog": ((0.022, 0.036, 0.024), (0.070, 0.100, 0.058), (0.215, 0.235, 0.140), (0.210, 0.095, 0.070), ((0.045, 0.090, 0.014), 0.95)),
         "stone": ((0.070, 0.072, 0.076), (0.190, 0.190, 0.188), (0.390, 0.370, 0.340), (0.280, 0.150, 0.125), ((0.260, 0.265, 0.190), 0.60)),
         "ash": ((0.012, 0.011, 0.012), (0.042, 0.036, 0.035), (0.150, 0.110, 0.095), (0.280, 0.050, 0.025), ((0.230, 0.215, 0.200), 0.45)),
         "clay": ((0.095, 0.040, 0.022), (0.235, 0.110, 0.062), (0.440, 0.265, 0.180), (0.330, 0.090, 0.060), ((0.120, 0.115, 0.045), 0.30))}

#            the iris: its rim, itself, its light part
EYES = {"moor": ((0.16, 0.055, 0.008), (0.52, 0.23, 0.030), (0.86, 0.55, 0.12)), "bog": ((0.05, 0.08, 0.01), (0.27, 0.34, 0.05), (0.62, 0.70, 0.20)),
        "stone": ((0.10, 0.12, 0.13), (0.34, 0.37, 0.36), (0.68, 0.70, 0.64)), "ash": ((0.22, 0.02, 0.005), (0.62, 0.11, 0.015), (0.95, 0.42, 0.08)),
        "clay": ((0.12, 0.05, 0.01), (0.42, 0.20, 0.04), (0.78, 0.50, 0.16))}


def eye(coat="moor"):
    """A small round pupil: a troll looks at you, a snake looks past you."""
    return _eye(EYES[coat], 0.235, 0.25)


def troll(coat="moor"):
    """Hide like an old boot that was left in the rain: dark and cracked where weather and branches get at it, pale and veined on the belly, raw
    where it bends, green where it never dries, mud up to its shins."""
    dark, usual, pale, raw, (grown, much) = TROLL[coat]
    n = N("skin")
    m = n.math
    big, mid, small = n.noise(1.6, 4, 0.6), n.noise(7, 6, 0.68), n.noise(38, 5, 0.7)
    thick, crack, face = n.attr("M_thick"), n.attr("M_crack"), n.attr("M_face")
    base = n.ramp(m("ADD", m("MULTIPLY", big, 0.55), m("MULTIPLY", mid, 0.45)), (0.36, dark), (0.52, dim(usual, 0.75)), (0.70, dim(usual, 1.15)))
    way, spot = (n.new("ShaderNodeSeparateXYZ", Vector=v).outputs for v in (n.new("ShaderNodeNewGeometry").outputs["Normal"], n.at))
    under = n.ramp(m("ADD", 0.5, m("ADD", m("MULTIPLY", way[1], -0.28), m("ADD", m("MULTIPLY", way[2], -0.34), m("MULTIPLY", big, 0.20)))), (0.60, 0.0), (0.98, 1.0))      # pale where the sky never sees it
    base = n.mix(m("MULTIPLY", m("MULTIPLY", m("SUBTRACT", 1.0, thick), under), n.ramp(mid, (0.30, 0.20), (0.65, 0.70))), base, pale)
    base = n.mix(m("MULTIPLY", n.ramp(m("ADD", m("MULTIPLY", way[1], 0.35), m("ADD", m("MULTIPLY", way[2], 0.40), m("MULTIPLY", mid, 0.9))), (0.50, 0.0), (0.95, 1.0)), 0.70), base, dark)      # dark along the back
    base = n.mix(m("MULTIPLY", thick, n.ramp(n.attr("M_tone"), (0.1, 0.45), (0.8, 0.0))), base, dark)                              # every plate its own shade
    base = n.mix(m("MULTIPLY", thick, n.ramp(n.attr("M_tone2"), (0.55, 0.0), (1.0, 0.45))), base, dim(pale, 0.80))
    base = n.mix(n.ramp(n.noise(3.4, 6, 0.72), (0.52, 0.0), (0.68, 0.45)), base, n.mix(small, dim(raw, 0.55), dim(pale, 0.9)))                 # blotches
    base = n.mix(n.ramp(n.noise(17, 4, 0.6), (0.60, 0.0), (0.70, 0.60)), base, dim(dark, 0.70))                                     # liver spots
    base = n.mix(m("MULTIPLY", m("MAXIMUM", n.attr("M_red"), m("MULTIPLY", n.attr("M_nose"), 0.80)), m("ADD", 0.30, m("MULTIPLY", mid, 0.70))), base, raw)
    base = n.mix(m("MULTIPLY", n.attr("M_ear"), 0.35), base, n.mix(small, raw, pale))
    base = n.mix(m("MULTIPLY", n.attr("M_vein"), 0.55), base, (0.070, 0.062, 0.078))
    base = n.mix(m("MULTIPLY", n.attr("M_scar"), 0.80), base, n.mix(small, dim(raw, 1.1), dim(pale, 1.25)))
    base = n.mix(m("MULTIPLY", n.attr("M_callus"), 0.65), base, n.mix(small, dim(pale, 0.55), dim(pale, 1.05)))
    base = n.mix(m("MULTIPLY", m("MAXIMUM", n.attr("M_wart"), n.attr("M_wart2")), 0.60), base, n.mix(small, dim(raw, 0.6), dim(pale, 0.9)))
    base = n.mix(n.ramp(n.cells(120, "F1"), (0.0, 0.40), (0.24, 0.0)), base, dim(dark, 0.75))                                       # pores
    base = n.mix(m("MULTIPLY", crack, 0.85), base, dim(dark, 0.38))                                                               # dirt keeps in the cracks
    # what grows: where rain lies and sun doesn't, never where it rubs
    up = n.new("ShaderNodeSeparateXYZ", Vector=n.new("ShaderNodeNewGeometry").outputs["Normal"]).outputs[2]
    lie = m("MULTIPLY", n.ramp(m("ADD", m("MULTIPLY", up, 0.5), 0.5), (0.62, 0.0), (0.92, 1.0)), n.ramp(n.noise(4.5, 7, 0.75), (0.46, 0.0), (0.60, 1.0)))
    green = m("MULTIPLY", m("MULTIPLY", lie, much), m("SUBTRACT", 1.0, m("MULTIPLY", face, 0.75)))
    base = n.mix(green, base, n.mix(n.ramp(n.noise(90, 4, 0.7), (0.35, 0.0), (0.65, 1.0)), dim(grown, 0.45), dim(grown, 1.7)))
    # its mouth
    inside, lips = n.attr("M_inside"), n.attr("M_lips")
    base = n.mix(m("MULTIPLY", n.ramp(lips, (0.35, 0.0), (0.9, 0.75)), n.ramp(mid, (0.3, 0.6), (0.6, 1.0))), base, n.mix(small, dim(raw, 0.35), dim(raw, 0.85)))
    base = n.mix(n.ramp(inside, (0.25, 0.0), (0.75, 1.0)), base, n.ramp(n.noise(24, 6, 0.7), (0.34, (0.045, 0.008, 0.010)), (0.55, (0.130, 0.026, 0.026)), (0.72, (0.240, 0.090, 0.078))))
    base = n.mix(m("MULTIPLY", n.ramp(n.attr("M_gum"), (0.30, 0.0), (0.75, 0.9)), m("MAXIMUM", inside, lips)), base, n.mix(small, (0.075, 0.016, 0.018), (0.230, 0.075, 0.068)))
    base = n.mix(m("MULTIPLY", n.ramp(n.attr("M_tongue"), (0.45, 0.0), (0.72, 0.95)), inside), base, n.ramp(n.noise(130, 3), (0.38, (0.170, 0.045, 0.052)), (0.62, (0.370, 0.150, 0.140))))
    base = n.mix(n.ramp(n.attr("M_lids"), (0.35, 0.0), (0.85, 0.75)), base, n.mix(small, dim(raw, 0.45), dim(raw, 1.0)))
    # mud: thick on the feet, splashed up the shins, on the knuckles it leans on
    z = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]
    mud = n.ramp(m("SUBTRACT", m("ADD", 0.62, m("MULTIPLY", n.noise(9, 7, 0.75), 0.75)), m("MULTIPLY", z, 1.35)), (0.42, 0.0), (0.62, 0.92))
    base = n.mix(mud, base, n.mix(small, (0.050, 0.034, 0.022), (0.150, 0.110, 0.074)))
    fine = n.bump(n.cells(360), 0.0008, 0.5)
    fine = n.bump(n.noise(150, 4, 0.7), 0.0018, 0.55, fine)
    fine = n.bump(n.cells(140), 0.0016, m("SUBTRACT", 0.65, m("MULTIPLY", inside, 0.55)), fine)
    fine = n.bump(n.noise(48, 5, 0.66), 0.0050, 0.5, fine)
    fine = n.bump(m("MULTIPLY", green, n.noise(110, 4, 0.75)), 0.0060, 0.8, fine)
    soaked = m("MAXIMUM", inside, m("MAXIMUM", m("MULTIPLY", n.ramp(lips, (0.4, 0.0), (0.9, 1.0)), 0.7), n.ramp(n.attr("M_lids"), (0.3, 0.0), (0.7, 0.8))))
    sweat = m("MULTIPLY", n.ramp(n.noise(5, 6, 0.7), (0.42, 0.0), (0.66, 0.55)), m("SUBTRACT", 1.0, m("MAXIMUM", green, mud)))
    wet = m("MAXIMUM", soaked, m("MULTIPLY", sweat, m("ADD", 0.45, m("MULTIPLY", face, 0.40))))
    rough = m("MAXIMUM", 0.16, m("SUBTRACT", m("ADD", 0.56, m("MULTIPLY", small, 0.30)), m("MULTIPLY", wet, 0.48)))
    return finish(n, base, rough, fine, m("MULTIPLY", wet, 0.8), 0.16, (1.0, 0.36, 0.20))


def hard(kind, coat="moor"):
    n = N(kind)
    f = n.noise
    if kind == "hair":
        col = {"stone": (0.42, 0.40, 0.36), "ash": (0.020, 0.018, 0.018), "bog": (0.040, 0.050, 0.022)}.get(coat, (0.055, 0.035, 0.020))
        return n.set(Base_Color=n.ramp(f(14, 4), (0.35, dim(col, 0.45)), (0.65, dim(col, 1.7))), Roughness=0.42, Normal=n.bump(f(300, 2), 0.0004, 0.4))
    if kind == "nail":                                                                                    # horn, split and packed with dirt
        g = f(46, 6, 0.7, (1, 1, 0.3))
        return n.set(Base_Color=n.ramp(m2(n, g), (0.34, (0.035, 0.022, 0.014)), (0.50, (0.170, 0.115, 0.066)), (0.68, (0.420, 0.330, 0.215))), Roughness=0.38, Normal=n.bump(g, 0.0022, 0.7, n.bump(f(210, 3), 0.0006, 0.5)), Subsurface_Weight=0.05, Subsurface_Scale=0.004)
    if kind == "hide":                                                                                    # a pelt worn flesh side out: greasy, scraped, stiff at the edges
        g, b = f(9, 6, 0.7), f(60, 5, 0.7)
        t = n.attr("M_edge")
        col = n.ramp(g, (0.34, (0.060, 0.036, 0.020)), (0.50, (0.165, 0.105, 0.060)), (0.68, (0.300, 0.215, 0.135)))
        col = n.mix(n.ramp(f(3.1, 5), (0.50, 0.0), (0.66, 0.65)), col, (0.045, 0.026, 0.016))
        col = n.mix(n.math("MULTIPLY", t, 0.7), col, (0.050, 0.032, 0.021))
        col = n.mix(n.ramp(n.cells(85), (0.0, 0.55), (0.10, 0.0)), col, (0.050, 0.030, 0.018))
        return n.set(Base_Color=col, Roughness=n.math("ADD", 0.50, n.math("MULTIPLY", b, 0.35)), Normal=n.bump(n.cells(170), 0.0012, 0.6, n.bump(b, 0.0040, 0.7, n.bump(f(22, 5), 0.0080, 0.5))))
    if kind == "rope":
        g = f(70, 5, 0.7)
        return n.set(Base_Color=n.ramp(g, (0.34, (0.050, 0.034, 0.020)), (0.62, (0.225, 0.165, 0.095))), Roughness=0.9, Normal=n.bump(f(260, 4, 0.7), 0.0018, 0.9))
    if kind == "bone":
        return bone()
    return _hard(kind)


def m2(n, g):
    return n.math("ADD", n.math("MULTIPLY", g, 0.75), n.math("MULTIPLY", n.noise(8, 3), 0.25))


def bone(age=0.6):
    """Old bone: brown where earth lay on it, chalk on the knobs, hairline cracks along the grain."""
    n = N("bone")
    m = n.math
    a, b, c = n.noise(6, 6, 0.7), n.noise(34, 6, 0.7), n.noise(130, 4, 0.7)
    col = n.ramp(m("ADD", m("MULTIPLY", a, 0.6), m("MULTIPLY", b, 0.4)), (0.34, (0.120, 0.070, 0.034)), (0.48, (0.330, 0.235, 0.130)), (0.66, (0.620, 0.520, 0.370)))
    col = n.mix(n.ramp(n.cells(26), (0.0, 0.75), (0.018, 0.0)), col, (0.060, 0.034, 0.018))
    col = n.mix(n.ramp(c, (0.62, 0.0), (0.74, 0.7)), col, (0.085, 0.050, 0.026))
    return n.set(Base_Color=col, Roughness=m("ADD", 0.45, m("MULTIPLY", b, 0.35)), Normal=n.bump(c, 0.0008, 0.6, n.bump(b, 0.0022, 0.5)), Subsurface_Weight=0.08, Subsurface_Scale=0.004)


# body.py finds them here
_all.SKIN.update(Troll=troll)
WHO = {"Troll": lambda kind, coat="moor": eye(coat) if kind == "eye" else hard(kind, coat)}
