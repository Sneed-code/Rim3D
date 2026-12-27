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
    if kind == "tooth":
        return teeth()
    return _hard(kind)


def m2(n, g):
    return n.math("ADD", n.math("MULTIPLY", g, 0.75), n.math("MULTIPLY", n.noise(8, 3), 0.25))


def bone(age=0.6, tone="grave", light=None):
    """Old bone: brown where earth lay on it, chalk on the knobs, hairline cracks along the grain, no two quite alike. `tone`: grave, ivory (a lich keeps
    itself clean), bog (tanned black), ash (burnt). `light`: what burns in the signs cut into it (M_rune)."""
    n = N("bone")
    m = n.math
    low, mid, high = {"grave": ((0.105, 0.060, 0.028), (0.310, 0.215, 0.115), (0.600, 0.495, 0.345)), "ivory": ((0.170, 0.115, 0.060), (0.430, 0.335, 0.205), (0.690, 0.610, 0.450)),
                      "bog": ((0.018, 0.011, 0.007), (0.075, 0.042, 0.022), (0.190, 0.120, 0.066)), "ash": ((0.018, 0.017, 0.017), (0.090, 0.086, 0.084), (0.420, 0.405, 0.390))}[tone]
    a, b, c = n.noise(6, 6, 0.7), n.noise(34, 6, 0.7), n.noise(130, 4, 0.7)
    own = m("MULTIPLY", m("SUBTRACT", n.attr("M_own"), 0.5), 0.10)
    col = n.ramp(m("ADD", own, m("ADD", m("MULTIPLY", a, 0.6), m("MULTIPLY", b, 0.4))), (0.36, low), (0.49, mid), (0.64, high))
    col = n.mix(m("MULTIPLY", n.attr("M_knob"), 0.35), col, high)
    col = n.mix(n.ramp(n.cells(26), (0.0, 0.70 * age), (0.018, 0.0)), col, dim(low, 0.5))
    col = n.mix(m("MULTIPLY", n.attr("M_crack"), 0.85), col, dim(low, 0.35))
    col = n.mix(m("MULTIPLY", n.attr("M_pit"), 0.55), col, dim(low, 0.55))
    col = n.mix(n.ramp(c, (0.62, 0.0), (0.74, 0.65)), col, dim(low, 0.8))
    col = n.mix(n.ramp(n.noise(11, 7, 0.75), (0.54, 0.0), (0.66, 0.60)), col, n.mix(b, dim(low, 0.7), mid))                       # stains
    ao = n.new("ShaderNodeAmbientOcclusion", Distance=0.03)
    col = n.mix(n.ramp(ao.outputs["AO"], (0.35, 0.80), (0.85, 0.0)), col, dim(low, 0.45))                                         # dirt stays where nothing wipes it out
    if light:
        r = n.attr("M_rune")
        col = n.mix(r, col, dim(light, 0.12))
        n.set(Emission_Color=(*light, 1.0), Emission_Strength=m("MULTIPLY", m("MULTIPLY", r, r), m("MULTIPLY", 1.6, n.ramp(b, (0.35, 0.35), (0.6, 1.0)))))
    return n.set(Base_Color=col, Roughness=m("ADD", 0.42, m("MULTIPLY", b, 0.38)), Normal=n.bump(c, 0.0006, 0.6, n.bump(n.cells(300), 0.0003, 0.5, n.bump(b, 0.0016, 0.5))), Subsurface_Weight=0.08, Subsurface_Scale=0.004)


def teeth():
    n = N("tooth")
    b = n.noise(90, 5, 0.7)
    return n.set(Base_Color=n.ramp(n.math("ADD", n.math("MULTIPLY", b, 0.6), n.math("MULTIPLY", n.noise(14, 4), 0.4)), (0.36, (0.120, 0.070, 0.030)), (0.52, (0.420, 0.310, 0.165)), (0.68, (0.660, 0.560, 0.380))), Roughness=0.25, Normal=n.bump(b, 0.0004, 0.4), Subsurface_Weight=0.1, Subsurface_Scale=0.003)


# ---------------------------------------------------------------- what the dead wear
#          bone     the light in it        robe (deep, itself, worn)                                                              its second cloth                              gilt or silver
DEAD = {"crypt": ("ivory", (0.10, 1.00, 0.62), ((0.010, 0.006, 0.014), (0.046, 0.020, 0.050), (0.150, 0.095, 0.130)), ((0.060, 0.008, 0.012), (0.190, 0.030, 0.034)), "gold"),
        "drowned": ("bog", (0.30, 0.95, 0.20), ((0.006, 0.010, 0.009), (0.022, 0.040, 0.034), (0.095, 0.120, 0.090)), ((0.030, 0.034, 0.014), (0.110, 0.105, 0.045)), "bronze"),
        "ember": ("ash", (1.00, 0.30, 0.04), ((0.007, 0.006, 0.006), (0.030, 0.024, 0.022), (0.120, 0.080, 0.060)), ((0.080, 0.012, 0.006), (0.260, 0.050, 0.020)), "iron"),
        "frost": ("ivory", (0.22, 0.62, 1.00), ((0.020, 0.024, 0.032), (0.082, 0.098, 0.125), (0.260, 0.290, 0.330)), ((0.014, 0.020, 0.050), (0.050, 0.080, 0.170)), "silver")}


#              deep, itself, worn: what the wraith is wrapped in
SHROUD = {"crypt": ((0.006, 0.006, 0.008), (0.030, 0.030, 0.036), (0.120, 0.118, 0.122)), "drowned": ((0.006, 0.012, 0.010), (0.026, 0.048, 0.040), (0.110, 0.140, 0.105)),
          "ember": ((0.012, 0.005, 0.004), (0.062, 0.018, 0.012), (0.170, 0.080, 0.050)), "frost": ((0.085, 0.092, 0.105), (0.290, 0.310, 0.340), (0.560, 0.580, 0.600))}


def cloth(coat="crypt", which=0, trim=True):
    """Rotten finery: a weave that shows, a pattern woven in that is nearly gone, gold thread along its borders, damp from the floor up, dust on the shoulders.
    M_u, M_down: where on the cloth, in metres (round it, and down it); M_v: how far down, 0 to 1; M_edge: where it is torn or ends."""
    _, _, one, two, metal = DEAD[coat]
    deep, mid, worn = SHROUD[coat] if which == 2 else one if which == 0 else (dim(two[0], 0.5), two[0], two[1])
    n = N("cloth")
    m = n.math
    u, v, down, edge = n.attr("M_u"), n.attr("M_v"), n.attr("M_down"), n.attr("M_edge")
    at = lambda a, b: n.new("ShaderNodeCombineXYZ", X=m("MULTIPLY", u, a), Y=m("MULTIPLY", down, b), Z=n.attr("M_make")).outputs[0]
    tex = lambda w, s, d=4, r=0.65: n.new("ShaderNodeTexNoise", Vector=w, Scale=s, Detail=d, Roughness=r).outputs[0]
    warp, weft = m("SINE", m("MULTIPLY", u, 1500.0)), m("SINE", m("MULTIPLY", down, 1300.0))
    weave = m("MULTIPLY", m("ADD", warp, weft), 0.25)
    folds, fuzz = n.noise(5, 7, 0.72), n.noise(70, 5, 0.72)
    streak = tex(at(32, 2.4), 1.0, 6, 0.7)                                                         # rain and years run down it
    base = n.ramp(m("ADD", m("MULTIPLY", folds, 0.5), m("ADD", m("MULTIPLY", streak, 0.35), m("MULTIPLY", fuzz, 0.15))), (0.36, deep), (0.50, mid), (0.67, worn))
    plain = base
    # the woven pattern: a trellis with a flower in every field
    a, b = m("MULTIPLY", u, 12.5), m("MULTIPLY", down, 11.0)
    p, q = m("SUBTRACT", m("FRACT", m("ADD", a, b)), 0.5), m("SUBTRACT", m("FRACT", m("SUBTRACT", a, b)), 0.5)
    r = m("SQRT", m("ADD", m("MULTIPLY", p, p), m("MULTIPLY", q, q)))
    leaf = m("ADD", 0.17, m("MULTIPLY", 0.10, m("COSINE", m("MULTIPLY", m("ARCTAN2", q, p), 4.0))))
    flower = n.ramp(m("ADD", 0.5, m("MULTIPLY", m("SUBTRACT", leaf, r), 12.0)), (0.45, 0.0), (0.60, 1.0))
    bars = n.ramp(m("MINIMUM", m("SUBTRACT", 0.5, m("ABSOLUTE", p)), m("SUBTRACT", 0.5, m("ABSOLUTE", q))), (0.018, 1.0), (0.040, 0.0))
    left = n.ramp(n.noise(3.2, 6, 0.75), (0.44, 0.0), (0.60, 1.0))
    woven = m("MULTIPLY", m("MAXIMUM", flower, bars), m("MULTIPLY", left, 0.60))
    thread = n.mix(fuzz, dim(METAL[metal][1], 0.45), dim(METAL[metal][2], 0.75))
    base = n.mix(woven, base, n.mix(0.45, worn, thread))
    if which == 2:                                             # a winding sheet has no pattern
        base, woven, trim = plain, m("MULTIPLY", woven, 0.0), False
    if trim:
        band = m("MULTIPLY", n.ramp(m("ABSOLUTE", m("SUBTRACT", v, 0.93)), (0.022, 1.0), (0.028, 0.0)), n.ramp(n.noise(6, 5, 0.7), (0.40, 0.0), (0.52, 1.0)))
        key = n.ramp(m("ABSOLUTE", m("SUBTRACT", m("FRACT", m("MULTIPLY", u, 24.0)), 0.5)), (0.16, 1.0), (0.22, 0.35))
        base = n.mix(m("MULTIPLY", band, key), base, thread)
        woven = m("MAXIMUM", woven, m("MULTIPLY", band, key))
    base = n.mix(m("MULTIPLY", n.ramp(m("ADD", v, m("MULTIPLY", m("SUBTRACT", n.noise(4, 6, 0.75), 0.5), 0.9)), (0.72, 0.0), (1.0, 0.75)), 1.0), base, n.mix(fuzz, (0.020, 0.016, 0.012), (0.085, 0.070, 0.052)))      # damp and dirt from the floor
    up = n.new("ShaderNodeSeparateXYZ", Vector=n.new("ShaderNodeNewGeometry").outputs["Normal"]).outputs[2]
    base = n.mix(m("MULTIPLY", n.ramp(up, (0.35, 0.0), (0.85, 0.55)), n.ramp(n.noise(20, 5, 0.7), (0.40, 0.2), (0.60, 1.0))), base, (0.255, 0.240, 0.215))      # dust
    age = m("ADD", m("MULTIPLY", n.noise(1.7, 5, 0.7), 0.6), m("MULTIPLY", tex(at(5, 1.0), 1.0, 5, 0.7), 0.4))
    base = n.mix(n.ramp(age, (0.40, 0.80), (0.56, 0.0)), base, dim(deep, 1.3))                    # great dark stains, and what the light bleached
    base = n.mix(n.ramp(age, (0.55, 0.0), (0.68, 0.45)), base, worn)
    base = n.mix(m("MULTIPLY", edge, 0.6), base, dim(deep, 0.7))
    base = n.mix(n.ramp(n.noise(26, 6, 0.75), (0.63, 0.0), (0.70, 0.55)), base, n.mix(fuzz, (0.120, 0.125, 0.095), (0.230, 0.235, 0.190)))      # mould
    bump = n.bump(weave, 0.0006, 0.35, n.bump(fuzz, 0.0016, 0.6, n.bump(woven, 0.0012, 0.6, n.bump(n.noise(24, 5), 0.0050, 0.35))))
    return n.set(Base_Color=base, Roughness=m("SUBTRACT", 0.92, m("MULTIPLY", woven, 0.35)), Normal=bump, Sheen_Weight=0.25, Sheen_Roughness=0.5)


#         tarnish, itself, where it is rubbed bright, how rough
METAL = {"gold": ((0.042, 0.026, 0.012), (0.330, 0.185, 0.055), (0.820, 0.560, 0.220)), "bronze": ((0.040, 0.095, 0.070), (0.200, 0.120, 0.055), (0.560, 0.360, 0.180)),
         "silver": ((0.030, 0.030, 0.034), (0.300, 0.300, 0.310), (0.760, 0.770, 0.790)), "iron": ((0.080, 0.032, 0.014), (0.090, 0.085, 0.082), (0.360, 0.350, 0.340)), "steel": ((0.095, 0.045, 0.022), (0.205, 0.205, 0.210), (0.520, 0.525, 0.540))}


def metal(kind="gold"):
    """Old metal: bright only on its edges, black or green or red in every hollow, dented and scratched."""
    low, mid, high = METAL[kind]
    n = N("metal")
    m = n.math
    a, b, c = n.noise(9, 7, 0.72), n.noise(55, 6, 0.72), n.noise(3, 4)
    rust = n.ramp(m("ADD", m("MULTIPLY", a, 0.65), m("MULTIPLY", b, 0.35)), (0.41, 0.0), (0.56, 0.90))
    ao = n.new("ShaderNodeAmbientOcclusion", Distance=0.02).outputs["AO"]
    rust = m("MAXIMUM", rust, n.ramp(ao, (0.40, 0.95), (0.85, 0.0)))
    point = n.new("ShaderNodeNewGeometry").outputs["Pointiness"]
    rub = m("MULTIPLY", n.ramp(point, (0.505, 0.0), (0.56, 1.0)), n.ramp(b, (0.35, 0.3), (0.6, 1.0)))
    base = n.mix(rub, n.mix(n.ramp(c, (0.35, 0.0), (0.65, 1.0)), dim(mid, 0.6), mid), high)
    base = n.mix(rust, base, n.mix(b, dim(low, 0.4), dim(low, 1.5)))
    scratch = n.ramp(m("ABSOLUTE", m("SUBTRACT", n.noise(16, 2, 0.5, (1, 1, 7)), 0.5)), (0.0, 1.0), (0.008, 0.0))
    dent = n.noise(26, 3)
    return n.set(Base_Color=base, Metallic=m("SUBTRACT", 1.0, m("MULTIPLY", rust, 0.75)), Roughness=m("ADD", 0.28, m("ADD", m("MULTIPLY", rust, 0.50), m("MULTIPLY", b, 0.16))),
                 Normal=n.bump(b, 0.0008, 0.5, n.bump(scratch, 0.0004, -0.5, n.bump(dent, 0.0040, 0.35))))


def mail():
    """Rings through rings, brown where the damp got at them, some gone."""
    mat = metal("steel")
    n = N.__new__(N)
    n.t, n.m = mat.node_tree, mat
    n.p = next(x for x in n.t.nodes if x.type == "BSDF_PRINCIPLED")
    n.at = n.new("ShaderNodeNewGeometry").outputs["Position"]
    m = n.math
    u, v = m("MULTIPLY", n.attr("M_u"), 150.0), m("MULTIPLY", n.attr("M_down"), 210.0)
    row = m("FLOOR", v)
    x = m("SUBTRACT", m("FRACT", m("ADD", u, m("MULTIPLY", row, 0.5))), 0.5)
    y = m("SUBTRACT", m("FRACT", v), 0.5)
    r = m("SQRT", m("ADD", m("MULTIPLY", x, x), m("MULTIPLY", y, y)))
    ring = n.ramp(m("ABSOLUTE", m("SUBTRACT", r, 0.40)), (0.05, 1.0), (0.17, 0.0))
    was = n.p.inputs["Base Color"].links[0].from_socket
    return n.set(Base_Color=n.mix(ring, (0.010, 0.008, 0.007), was), Normal=n.bump(ring, 0.0030, 1.0))


def leather():
    n = N("leather")
    a, b = n.noise(12, 6, 0.7), n.noise(80, 5, 0.7)
    col = n.ramp(n.math("ADD", n.math("MULTIPLY", a, 0.6), n.math("MULTIPLY", b, 0.4)), (0.36, (0.016, 0.010, 0.007)), (0.50, (0.060, 0.034, 0.020)), (0.66, (0.170, 0.105, 0.062)))
    crack = n.ramp(n.cells(60), (0.0, 1.0), (0.035, 0.0))
    return n.set(Base_Color=n.mix(n.math("MULTIPLY", crack, 0.7), col, (0.150, 0.105, 0.070)), Roughness=n.math("ADD", 0.45, n.math("MULTIPLY", b, 0.35)), Normal=n.bump(crack, 0.0010, -0.6, n.bump(b, 0.0010, 0.6)))


def wood():
    n = N("wood")
    a, b = n.noise(18, 7, 0.7, (1, 1, 0.08)), n.noise(120, 4, 0.7, (1, 1, 0.1))
    return n.set(Base_Color=n.ramp(n.math("ADD", n.math("MULTIPLY", a, 0.7), n.math("MULTIPLY", b, 0.3)), (0.34, (0.010, 0.007, 0.006)), (0.52, (0.046, 0.030, 0.021)), (0.70, (0.130, 0.090, 0.062))), Roughness=0.62, Normal=n.bump(a, 0.0030, 0.8, n.bump(b, 0.0010, 0.6)))


def ghost_light(colour, much=2.0):
    """What burns in it: white at the heart, its own colour outside."""
    n = N("glow")
    f = n.noise(30, 5, 0.7)
    face = n.new("ShaderNodeLayerWeight", Blend=0.35).outputs["Facing"]
    c = n.mix(n.ramp(face, (0.1, 0.0), (0.7, 1.0)), tuple(0.12 + 0.88 * q for q in colour), colour)
    n.set(Base_Color=(*dim(colour, 0.25), 1.0), Roughness=0.15)
    return n.set(Emission_Color=c, Emission_Strength=n.math("MULTIPLY", much, n.ramp(f, (0.3, 0.55), (0.6, 1.0))))


def dead(kind, coat="crypt"):
    tone, light, _, _, gilt = DEAD[coat]
    if kind == "bone":
        return bone(0.8, tone, light)
    if kind == "tooth":
        return teeth()
    if kind == "shroud":
        return cloth(coat, 2)
    if kind == "void":
        return N("void").set(Base_Color=(0.0015, 0.0015, 0.002, 1.0), Roughness=1.0, Specular_IOR_Level=0.0)
    if kind in ("cloth", "cloth2"):
        return cloth(coat, int(kind == "cloth2"))
    if kind == "gold":
        return metal(gilt)
    if kind == "mail":
        return mail()
    if kind in ("steel", "iron"):
        return metal("iron" if kind == "iron" else "steel")
    if kind == "leather":
        return leather()
    if kind == "wood":
        return wood()
    if kind == "glow":
        return ghost_light(light)
    if kind == "gem":
        n = N("gem")
        return n.set(Base_Color=n.mix(n.noise(60, 4), (0.050, 0.002, 0.006), (0.230, 0.010, 0.022)), Roughness=0.08, Coat_Weight=1.0)
    return hard(kind)


# body.py finds them here
_all.SKIN.update(Troll=troll)
WHO = {"Troll": lambda kind, coat="moor": eye(coat) if kind == "eye" else hard(kind, coat)}
WHO.update({k: dead for k in ("Lich", "Wraith", "Skeleton", "DeadKnight", "DeadGuard")})
