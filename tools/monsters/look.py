"""What the three are made of, as Blender materials: body.py bakes them into the game's pictures, show.py shows them. `glow` is what the
game draws as light of its own (the Porch Light's lantern), so a picture made here lights up the way the game does."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../party_line"))
from flesh import N  # noqa: E402


GLOW = 4.0                                                # the strength a white dot in the glow picture stands for


def height(n):
    return n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]


def finish(n, base, rough, fine, wet=0.0, sss=0.35, radius=(1.0, 0.32, 0.17), glow=None, power=0.0):
    n.p.subsurface_method = "RANDOM_WALK"
    n.set(Base_Color=base, Roughness=rough, Normal=fine, Subsurface_Weight=sss, Subsurface_Radius=radius, Subsurface_Scale=0.010, Coat_Weight=wet, Coat_Roughness=0.10)
    if glow is not None:
        n.set(Emission_Color=glow, Emission_Strength=power)
    return n.m


def porch(lit=1.0):
    """Stands in the wet for years and nobody touches it: hide gone the colour of bark, green where the moss starts, bare red at the joints."""
    n = N("skin")
    big, mid = n.noise(2.3, 4, 0.6, (1, 1, 0.45)), n.noise(11, 6, 0.68, (1, 1, 0.5))
    base = n.ramp(big, (0.36, (0.058, 0.045, 0.034)), (0.50, (0.125, 0.092, 0.066)), (0.64, (0.225, 0.175, 0.130)))
    base = n.mix(n.ramp(mid, (0.44, 0.0), (0.68, 0.72)), base, (0.20, 0.185, 0.150))                                   # grey scale, as on old trunks
    base = n.mix(n.ramp(n.noise(27, 5, 0.7), (0.32, 0.85), (0.54, 0.0)), base, (0.030, 0.023, 0.018))
    up = n.new("ShaderNodeSeparateXYZ", Vector=n.new("ShaderNodeNewGeometry").outputs["Normal"]).outputs[2]
    green = n.math("MULTIPLY", n.ramp(n.noise(5.5, 6, 0.7), (0.44, 0.0), (0.62, 1.0)), n.math("ADD", 0.35, n.math("MULTIPLY", up, 0.55)))
    base = n.mix(green, base, n.ramp(n.noise(48, 4), (0.35, (0.030, 0.052, 0.016)), (0.65, (0.105, 0.135, 0.040))))
    spots = n.ramp(n.cells(17, "F1"), (0.10, 1.0), (0.17, 0.0))                                                       # pale rounds of lichen
    base = n.mix(n.math("MULTIPLY", spots, n.ramp(n.noise(3.1), (0.50, 0.0), (0.60, 0.8))), base, (0.36, 0.40, 0.31))
    base = n.mix(n.math("MULTIPLY", n.attr("M_red"), 0.75), base, (0.27, 0.070, 0.045))
    base = n.mix(n.ramp(n.attr("M_callus"), (0.2, 0.0), (0.8, 0.85)), base, n.ramp(n.noise(70, 4), (0.35, (0.30, 0.225, 0.13)), (0.65, (0.52, 0.42, 0.27))))
    base = n.mix(n.ramp(n.attr("M_fungus"), (0.3, 0.0), (0.7, 1.0)), base, n.ramp(n.noise(36, 3, 0.5, (0.3, 0.3, 3)), (0.36, (0.20, 0.105, 0.040)), (0.52, (0.44, 0.27, 0.12)), (0.66, (0.70, 0.60, 0.42))))
    z = height(n)
    mud = n.ramp(n.math("SUBTRACT", n.math("ADD", 0.62, n.math("MULTIPLY", n.noise(13, 6), 0.6)), n.math("MULTIPLY", z, 0.95)), (0.30, 0.0), (0.62, 0.9))
    base = n.mix(mud, base, (0.052, 0.037, 0.024))
    pane, bulb, throat, lip = (n.attr("M_" + k) for k in ("pane", "bulb", "throat", "lip"))
    vein = n.ramp(n.cells(23), (0.0, 1.0), (0.055, 0.0))
    fine_vein = n.ramp(n.cells(62), (0.0, 0.7), (0.04, 0.0))
    skin = n.mix(n.noise(7, 5), (0.44, 0.17, 0.045), (0.60, 0.30, 0.10))
    skin = n.mix(n.math("MAXIMUM", vein, fine_vein), skin, (0.155, 0.018, 0.012))
    is_pane = n.ramp(pane, (0.18, 0.0), (0.55, 1.0))
    base = n.mix(is_pane, base, skin)
    base = n.mix(n.ramp(throat, (0.35, 0.0), (0.75, 1.0)), base, (0.22, 0.020, 0.014))
    base = n.mix(n.ramp(lip, (0.3, 0.0), (0.8, 0.8)), base, (0.070, 0.018, 0.014))
    base = n.mix(n.ramp(bulb, (0.4, 0.0), (0.8, 1.0)), base, (0.80, 0.50, 0.20))
    fine = n.bump(n.cells(230), 0.0011, 0.5)
    fine = n.bump(n.noise(60, 5, 0.7, (1, 1, 0.22)), 0.0060, 0.75, fine)                                                # creases run down it like bark's
    fine = n.bump(n.noise(17, 5, 0.65, (1, 1, 0.3)), 0.016, 0.55, fine)
    fine = n.bump(vein, 0.0012, 0.35, fine)
    wet = n.math("MAXIMUM", n.ramp(throat, (0.2, 0.0), (0.7, 1.0)), n.ramp(bulb, (0.3, 0.0), (0.7, 1.0)))
    rough = n.math("SUBTRACT", n.math("ADD", 0.62, n.math("MULTIPLY", n.noise(40, 4), 0.25)), n.math("MULTIPLY", n.math("MAXIMUM", wet, n.math("MULTIPLY", is_pane, 0.55)), 0.52))
    # Its light: through the panes, darker where the veins and bones are, strongest beside the bulb.
    warm = n.mix(n.ramp(bulb, (0.4, 0.0), (0.9, 1.0)), n.mix(n.math("MAXIMUM", vein, n.math("MULTIPLY", fine_vein, 0.8)), n.mix(n.noise(7, 5), (0.95, 0.27, 0.035), (1.0, 0.43, 0.085)), (0.30, 0.018, 0.006)), (1.0, 0.68, 0.30))
    much = n.math("ADD", n.math("MULTIPLY", is_pane, n.math("ADD", 0.22, n.math("MULTIPLY", n.noise(9, 4), 0.75))), n.math("MULTIPLY", n.ramp(bulb, (0.4, 0.0), (0.8, 1.0)), 7.0))
    much = n.math("ADD", much, n.math("MULTIPLY", n.ramp(throat, (0.4, 0.0), (0.9, 1.0)), 0.25))
    return finish(n, base, rough, fine, n.math("MULTIPLY", wet, 0.8), 0.25, glow=warm, power=n.math("MULTIPLY", much, 0.55 * lit))


def cradle():
    """Kept indoors and kept clean by people who are fond of it: pale, thin, veined, worn shiny where they lay on hands. Only its bed is raw."""
    n = N("skin")
    base = n.ramp(n.noise(1.9, 4, 0.6), (0.36, (0.36, 0.265, 0.215)), (0.50, (0.50, 0.385, 0.315)), (0.64, (0.61, 0.505, 0.425)))
    base = n.mix(n.ramp(n.noise(8, 6, 0.66), (0.47, 0.0), (0.74, 0.6)), base, (0.42, 0.175, 0.135))
    vein = n.ramp(n.cells(9.5), (0.0, 0.55), (0.035, 0.0))
    base = n.mix(n.math("MULTIPLY", vein, n.ramp(n.noise(3.5), (0.44, 0.0), (0.60, 1.0))), base, (0.20, 0.205, 0.255))
    base = n.mix(n.ramp(n.noise(24, 5, 0.7), (0.33, 0.7), (0.56, 0.0)), base, (0.52, 0.43, 0.38), "MULTIPLY")
    base = n.mix(n.ramp(n.cells(190, "F1"), (0.0, 0.32), (0.22, 0.0)), base, (0.24, 0.12, 0.085))
    base = n.mix(n.math("MULTIPLY", n.attr("M_red"), n.math("ADD", 0.25, n.math("MULTIPLY", n.noise(15, 5), 0.8))), base, (0.43, 0.115, 0.080))
    raw = n.ramp(n.noise(19, 6, 0.7), (0.34, (0.120, 0.014, 0.012)), (0.52, (0.33, 0.052, 0.040)), (0.68, (0.55, 0.20, 0.155)))
    base = n.mix(n.ramp(n.attr("M_bed"), (0.25, 0.0), (0.65, 1.0)), base, raw)
    base = n.mix(n.ramp(n.attr("M_fresh"), (0.25, 0.0), (0.85, 0.9)), base, (0.40, 0.060, 0.045))
    base = n.mix(n.ramp(n.attr("M_gum"), (0.35, 0.0), (0.8, 0.9)), base, (0.42, 0.115, 0.095))
    z = height(n)
    mud = n.ramp(n.math("SUBTRACT", n.math("ADD", 0.50, n.math("MULTIPLY", n.noise(14, 6), 0.55)), n.math("MULTIPLY", z, 3.0)), (0.15, 0.0), (0.65, 0.88))
    base = n.mix(mud, base, (0.105, 0.070, 0.045))
    fine = n.bump(n.cells(330), 0.0008, 0.5)
    fine = n.bump(n.noise(75, 5, 0.65, (1, 1, 2.0)), 0.0040, 0.55, fine)
    fine = n.bump(n.cells(88), 0.0010, 0.35, fine)
    fine = n.bump(n.noise(20, 4), 0.012, 0.40, fine)
    fine = n.bump(vein, 0.0014, 0.5, fine)
    wet = n.math("MAXIMUM", n.ramp(n.attr("M_wet"), (0.2, 0.0), (0.8, 1.0)), n.math("MAXIMUM", n.ramp(n.attr("M_bed"), (0.3, 0.0), (0.8, 0.9)), n.ramp(n.attr("M_gum"), (0.3, 0.0), (0.8, 0.9))))
    rough = n.math("SUBTRACT", n.math("ADD", 0.44, n.math("MULTIPLY", n.noise(55, 4), 0.20)), n.math("MULTIPLY", wet, 0.36))
    return finish(n, base, rough, fine, n.math("MULTIPLY", wet, 0.8), 0.42)


def undertow():
    """Weeks under water: grey-green and waxy, purple where it settled, white and wrinkled at the hands, crusted where nothing rubs."""
    n = N("skin")
    base = n.ramp(n.noise(1.6, 4, 0.6), (0.36, (0.135, 0.150, 0.130)), (0.50, (0.270, 0.285, 0.245)), (0.64, (0.400, 0.390, 0.335)))
    base = n.mix(n.ramp(n.noise(6.5, 6, 0.68), (0.46, 0.0), (0.70, 0.75)), base, (0.165, 0.095, 0.120))                 # marbling
    vein = n.ramp(n.cells(11), (0.0, 0.8), (0.05, 0.0))
    base = n.mix(n.math("MULTIPLY", vein, n.ramp(n.noise(2.7), (0.42, 0.0), (0.58, 1.0))), base, (0.075, 0.070, 0.090))
    base = n.mix(n.ramp(n.noise(31, 5, 0.7), (0.33, 0.8), (0.55, 0.0)), base, (0.42, 0.44, 0.38), "MULTIPLY")
    base = n.mix(n.math("MULTIPLY", n.attr("M_red"), n.math("ADD", 0.2, n.math("MULTIPLY", n.noise(15, 5), 0.8))), base, (0.255, 0.085, 0.085))
    slime = n.ramp(n.noise(4.2, 6, 0.72), (0.52, 0.0), (0.66, 0.75))
    base = n.mix(slime, base, n.ramp(n.noise(40), (0.4, (0.040, 0.060, 0.022)), (0.6, (0.110, 0.130, 0.045))))
    base = n.mix(n.ramp(n.attr("M_pale"), (0.2, 0.0), (0.9, 0.8)), base, n.ramp(n.noise(30, 5), (0.35, (0.37, 0.345, 0.305)), (0.65, (0.60, 0.565, 0.500))))
    base = n.mix(n.ramp(n.attr("M_crust"), (0.25, 0.0), (0.8, 0.85)), base, n.ramp(n.noise(75, 5, 0.7), (0.36, (0.20, 0.185, 0.145)), (0.62, (0.56, 0.54, 0.47))))
    base = n.mix(n.ramp(n.attr("M_lips"), (0.3, 0.0), (0.85, 0.9)), base, (0.165, 0.060, 0.085))
    base = n.mix(n.ramp(n.attr("M_throat"), (0.3, 0.0), (0.75, 1.0)), base, (0.062, 0.010, 0.012))
    base = n.mix(n.ramp(n.attr("M_tongue"), (0.45, 0.0), (0.75, 1.0)), base, n.ramp(n.noise(120, 3), (0.40, (0.26, 0.095, 0.105)), (0.62, (0.42, 0.22, 0.215))))
    z = height(n)
    sand = n.ramp(n.math("SUBTRACT", n.math("ADD", 0.46, n.math("MULTIPLY", n.noise(26, 6), 0.6)), n.math("MULTIPLY", z, 3.6)), (0.22, 0.0), (0.60, 0.92))
    base = n.mix(sand, base, n.ramp(n.noise(320, 2), (0.36, (0.20, 0.155, 0.105)), (0.64, (0.46, 0.38, 0.27))))
    fine = n.bump(n.cells(310), 0.0008, 0.45)
    fine = n.bump(n.noise(90, 5, 0.7, (1, 1, 2.4)), 0.0050, 0.7, fine)                                                 # skin that has soaked too long
    fine = n.bump(n.noise(20, 5), 0.013, 0.5, fine)
    fine = n.bump(vein, 0.0014, 0.5, fine)
    fine = n.bump(n.noise(150, 4, 0.8), 0.004, n.math("MULTIPLY", n.attr("M_crust"), 0.9), fine)
    rough = n.math("ADD", n.ramp(n.noise(9, 6, 0.7), (0.38, 0.12), (0.62, 0.40)), n.math("MULTIPLY", sand, 0.45))       # it has just come out
    return finish(n, base, rough, fine, n.math("SUBTRACT", 0.65, n.math("MULTIPLY", sand, 0.6)), 0.38, (0.8, 0.45, 0.30))


HIDES = {
    # its coats: crust, its cracks, bare hide on the stalks, face, pale points of skin, where blood shows
    "plum": ((0.020, 0.012, 0.016), (0.066, 0.031, 0.040), (0.066, 0.024, 0.030), (0.128, 0.050, 0.049), (0.290, 0.180, 0.112), (0.170, 0.020, 0.024)),
    "bog": ((0.020, 0.027, 0.017), (0.072, 0.080, 0.042), (0.062, 0.066, 0.040), (0.165, 0.150, 0.085), (0.370, 0.330, 0.190), (0.215, 0.060, 0.045)),
    "ash": ((0.026, 0.026, 0.030), (0.096, 0.094, 0.103), (0.100, 0.086, 0.095), (0.250, 0.205, 0.207), (0.470, 0.415, 0.370), (0.290, 0.070, 0.076)),
    "rust": ((0.026, 0.012, 0.009), (0.096, 0.036, 0.020), (0.082, 0.028, 0.019), (0.185, 0.082, 0.050), (0.380, 0.250, 0.140), (0.215, 0.030, 0.024)),
    "deep": ((0.010, 0.019, 0.028), (0.036, 0.066, 0.084), (0.040, 0.058, 0.074), (0.120, 0.130, 0.145), (0.330, 0.330, 0.300), (0.210, 0.045, 0.065)),
}


def onlooker(coat="plum"):
    """It has never had a dry day: crusted like a tree on top where the weather gets it, thin and veined round the eye and the bite, wet all over."""
    crust, plate, stalk, face, pale, blood = HIDES[coat]
    n = N("skin")
    dim = lambda c, k: tuple(x * k for x in c)
    big, mid, small = n.noise(3.1, 5, 0.62), n.noise(12, 6, 0.68), n.noise(46, 5, 0.7)
    tone = n.attr("M_tone")
    hard_ = n.mix(n.ramp(n.math("ADD", n.math("MULTIPLY", tone, 0.55), n.math("MULTIPLY", mid, 0.6)), (0.30, 0.0), (0.85, 1.0)), crust, plate)
    hard_ = n.mix(n.ramp(small, (0.46, 0.0), (0.74, 0.65)), hard_, dim(plate, 1.9))                                   # worn pale on the high spots
    soft_ = n.mix(n.ramp(mid, (0.36, 0.0), (0.66, 1.0)), dim(face, 0.52), face)
    soft_ = n.mix(n.ramp(big, (0.44, 0.0), (0.66, 0.60)), soft_, dim(pale, 0.60))
    soft_ = n.mix(n.ramp(n.noise(26, 5, 0.72), (0.52, 0.0), (0.70, 0.65)), soft_, blood)                              # blotches
    arm = n.mix(n.ramp(mid, (0.34, 0.0), (0.68, 1.0)), dim(stalk, 0.45), n.mix(n.ramp(big, (0.40, 0.0), (0.64, 0.8)), stalk, dim(face, 0.85)))
    base = n.mix(n.attr("M_crust"), soft_, hard_)
    base = n.mix(n.attr("M_stalk"), base, arm)
    base = n.mix(n.math("MULTIPLY", n.attr("M_bulb"), 0.75), base, n.mix(mid, dim(face, 0.9), n.mix(0.45, pale, blood)))
    base = n.mix(n.math("MULTIPLY", n.ramp(n.attr("M_tan"), (0.10, 0.0), (0.75, 0.85)), n.ramp(mid, (0.25, 0.45), (0.65, 1.0))), base, n.mix(small, dim(pale, 0.55), pale))
    base = n.mix(n.ramp(n.attr("M_root"), (0.25, 0.0), (0.9, 0.55)), base, dim(pale, 0.50))
    base = n.mix(n.math("MULTIPLY", n.attr("M_vein"), 0.60), base, tuple((a * 0.35 + b * 0.25) for a, b in zip(blood, (0.10, 0.05, 0.16))))
    base = n.mix(n.math("MULTIPLY", n.attr("M_wart"), 0.7), base, n.mix(small, pale, dim(blood, 1.2)))
    base = n.mix(n.ramp(n.cells(150, "F1"), (0.0, 0.40), (0.24, 0.0)), base, dim(crust, 0.8))                         # pores
    base = n.mix(n.math("MULTIPLY", n.attr("M_crack"), 0.80), base, dim(crust, 0.42))                                 # dirt keeps in the folds
    base = n.mix(n.ramp(n.attr("M_gill"), (0.25, 0.0), (0.75, 0.9)), base, n.mix(mid, dim(blood, 0.5), dim(blood, 1.35)))
    base = n.mix(n.ramp(n.attr("M_lips"), (0.30, 0.0), (0.90, 0.70)), base, n.mix(small, dim(blood, 0.25), n.mix(0.5, dim(face, 0.7), dim(blood, 0.7))))
    raw = n.ramp(n.noise(24, 6, 0.7), (0.34, (0.050, 0.009, 0.011)), (0.50, (0.130, 0.024, 0.025)), (0.70, (0.235, 0.085, 0.075)))
    base = n.mix(n.ramp(n.attr("M_in"), (0.35, 0.0), (0.85, 1.0)), base, raw)
    base = n.mix(n.math("MULTIPLY", n.ramp(n.attr("M_gum"), (0.35, 0.0), (0.75, 0.85)), n.attr("M_in")), base, n.mix(small, (0.060, 0.013, 0.017), (0.200, 0.062, 0.058)))
    base = n.mix(n.ramp(n.attr("M_throat"), (0.55, 0.0), (0.95, 0.75)), base, (0.030, 0.004, 0.005))
    base = n.mix(n.math("MULTIPLY", n.ramp(n.attr("M_tongue"), (0.45, 0.0), (0.72, 0.95)), n.attr("M_in")), base, n.ramp(n.noise(140, 3), (0.38, (0.165, 0.040, 0.050)), (0.62, (0.36, 0.135, 0.135))))
    base = n.mix(n.ramp(n.attr("M_lids"), (0.30, 0.0), (0.80, 0.92)), base, n.mix(small, dim(blood, 0.45), dim(blood, 1.25)))
    fine = n.bump(n.cells(420), 0.0007, 0.5)
    fine = n.bump(n.noise(170, 4, 0.7), 0.0016, 0.55, fine)
    fine = n.bump(n.cells(165), 0.0013, n.math("SUBTRACT", 0.6, n.math("MULTIPLY", n.attr("M_in"), 0.45)), fine)
    fine = n.bump(n.noise(62, 5, 0.66), 0.0045, 0.5, fine)
    # It is wet, but not evenly: water stands in the folds and films over the soft parts, the crust is dull between.
    film = n.ramp(n.noise(6.5, 6, 0.72), (0.30, 0.10), (0.54, 1.0))
    soaked = n.math("MAXIMUM", n.math("MAXIMUM", n.attr("M_in"), n.ramp(n.attr("M_lids"), (0.2, 0.0), (0.6, 1.0))), n.math("MAXIMUM", n.ramp(n.attr("M_lips"), (0.2, 0.0), (0.7, 1.0)), n.attr("M_gill")))
    wet = n.math("MAXIMUM", soaked, n.math("MULTIPLY", film, n.math("ADD", 0.68, n.math("MULTIPLY", n.math("MAXIMUM", n.attr("M_face"), n.attr("M_stalk")), 0.30))))
    rough = n.math("SUBTRACT", n.math("ADD", 0.46, n.math("MULTIPLY", small, 0.26)), n.math("MULTIPLY", wet, 0.40))
    return finish(n, base, rough, fine, n.math("MULTIPLY", wet, 0.95), 0.20, (1.0, 0.30, 0.18))


SKIN = {"PorchLight": porch, "Cradle": cradle, "Undertow": undertow, "Onlooker": onlooker}
IRIS = {"plum": ((0.30, 0.075, 0.004), (0.90, 0.42, 0.030), (1.0, 0.72, 0.16)), "bog": ((0.055, 0.110, 0.012), (0.36, 0.50, 0.050), (0.78, 0.82, 0.22)), "ash": ((0.20, 0.010, 0.008), (0.62, 0.050, 0.025), (0.95, 0.30, 0.10)),
        "rust": ((0.060, 0.100, 0.085), (0.26, 0.42, 0.33), (0.70, 0.80, 0.58)), "deep": ((0.050, 0.060, 0.110), (0.42, 0.50, 0.62), (0.90, 0.88, 0.70))}


def eye(coat="plum", wide=0.118, tall=0.47):
    """Its paint goes by where on the ball a point lies (M_ex, M_ey, M_ez, in radii, ez ahead): a slit (or a round hole: wide and tall alike), fibres that run out from it,
    a dark rim, a wet white with veins that come in from behind."""
    deep, mid, light = coat if isinstance(coat, tuple) else IRIS[coat]
    n = N("eye")
    x, y, z = n.attr("M_ex"), n.attr("M_ey"), n.attr("M_ez")
    m = n.math
    a, r = m("ARCTAN2", y, x), m("ARCCOSINE", m("MINIMUM", m("MAXIMUM", z, -1.0), 1.0))
    q = m("DIVIDE", r, 0.63)                                                                                          # 1 at the edge of the iris
    ring = lambda k: n.new("ShaderNodeCombineXYZ", X=m("MULTIPLY", m("COSINE", a), k), Y=m("MULTIPLY", m("SINE", a), k), Z=m("MULTIPLY", q, 0.16)).outputs[0]
    tex = lambda at, s, d, ro=0.6: n.new("ShaderNodeTexNoise", Vector=at, Scale=s, Detail=d, Roughness=ro).outputs[0]
    ball_ = n.new("ShaderNodeCombineXYZ", X=x, Y=y, Z=z).outputs[0]
    slit = m("MULTIPLY", m("SQRT", m("MAXIMUM", 0.0, m("SUBTRACT", 1.0, m("POWER", m("ABSOLUTE", m("DIVIDE", y, tall)), 2.2)))), wide)
    hole = m("SUBTRACT", m("ABSOLUTE", x), m("ADD", slit, m("MULTIPLY", m("SUBTRACT", tex(ball_, 22, 3), 0.5), 0.016)))        # under 0 inside the pupil
    pupil = n.ramp(m("ADD", 0.5, m("MULTIPLY", hole, 12.0)), (0.46, 1.0), (0.56, 0.0))
    fibre, coarse = tex(ring(1.0), 17, 6, 0.72), tex(ring(1.0), 5.0, 4)
    warped = m("ADD", q, m("MULTIPLY", m("SUBTRACT", coarse, 0.5), 0.35))
    iris = n.ramp(warped, (0.18, light), (0.42, mid), (0.78, tuple(p * 0.55 + s * 0.45 for p, s in zip(deep, mid))), (0.98, tuple(p * 0.35 for p in deep)))
    iris = n.mix(n.ramp(fibre, (0.38, 0.85), (0.56, 0.0)), iris, tuple(p * 0.45 for p in deep))
    iris = n.mix(n.ramp(fibre, (0.56, 0.0), (0.72, 0.65)), iris, light)
    iris = n.mix(n.ramp(tex(ball_, 9, 4), (0.56, 0.0), (0.66, 0.55)), iris, deep)                                              # freckles
    iris = n.mix(n.ramp(m("ADD", 0.5, m("MULTIPLY", hole, 5.0)), (0.50, 0.75), (0.80, 0.0)), iris, tuple(p * 0.5 for p in deep))   # it goes down into the pupil
    iris = n.mix(n.ramp(y, (0.05, 0.0), (0.55, 0.70)), iris, tuple(p * 0.22 for p in deep))                                    # shade of the dome's upper edge
    iris = n.mix(n.ramp(m("MULTIPLY", y, -1.0), (0.10, 0.0), (0.55, 0.38)), iris, light)                                       # light gathered below
    iris = n.mix(pupil, iris, (0.0022, 0.0016, 0.0016))
    white = n.ramp(tex(ball_, 4.0, 5), (0.35, (0.40, 0.27, 0.19)), (0.65, (0.66, 0.54, 0.43)))
    back = n.ramp(r, (0.0, 0.0), (0.62, 0.15), (1.0, 0.85))
    warp = n.new("ShaderNodeVectorMath")
    warp.operation = "MULTIPLY_ADD"
    warp.inputs[1].default_value, warp.inputs[2].default_value = (0.22, 0.22, 0.22), (0, 0, 0)
    n.t.links.new(n.new("ShaderNodeTexNoise", Vector=ball_, Scale=6.0, Detail=4.0).outputs[1], warp.inputs[0])
    n.t.links.new(ball_, warp.inputs[2])
    vein = lambda s, w: n.ramp(m("ABSOLUTE", m("SUBTRACT", tex(warp.outputs[0], s, 2, 0.5), 0.5)), (0.0, 1.0), (w, 0.0))
    red = m("MAXIMUM", vein(3.4, 0.020), m("MULTIPLY", vein(8.0, 0.026), 0.75))
    white = n.mix(m("MULTIPLY", red, back), white, (0.36, 0.030, 0.022))
    white = n.mix(m("MULTIPLY", back, 0.42), white, (0.42, 0.10, 0.070))
    base = n.mix(n.ramp(m("ADD", q, m("MULTIPLY", m("SUBTRACT", tex(ball_, 30, 3), 0.5), 0.10)), (0.95, 0.0), (1.07, 1.0)), iris, white)
    n.p.subsurface_method = "RANDOM_WALK"
    return n.set(Base_Color=base, Roughness=0.07, Coat_Weight=1.0, Coat_Roughness=0.015, Subsurface_Weight=0.10, Subsurface_Radius=(1.0, 0.4, 0.2), Subsurface_Scale=0.006, Normal=n.bump(tex(ball_, 60, 2), 0.0004, 0.10))




def hard(kind, coat="plum"):
    n = N(kind)
    f = n.noise
    if kind == "nail":
        return n.set(Base_Color=n.ramp(f(60, 5, 0.6, (1, 1, 0.2)), (0.35, (0.26, 0.17, 0.105)), (0.65, (0.56, 0.42, 0.29))), Roughness=0.28, Normal=n.bump(f(190, 2, 0.5, (1, 1, 0.15)), 0.0006, 0.5))
    if kind == "tooth":
        return n.set(Base_Color=n.ramp(f(70, 5, 0.6), (0.33, (0.32, 0.20, 0.085)), (0.62, (0.76, 0.66, 0.47))), Roughness=0.16, Normal=n.bump(f(260, 3), 0.0005, 0.35), Coat_Weight=0.7)
    if kind == "eye":
        return eye(coat)
    if kind == "fang":                                                                                                # brown where it leaves the gum, stained down its sides, clean where it bites
        t = n.attr("M_t")
        col = n.ramp(n.math("ADD", t, n.math("MULTIPLY", n.math("SUBTRACT", f(55, 5, 0.65, (1, 1, 0.22)), 0.5), 0.85)), (0.0, (0.050, 0.020, 0.010)), (0.28, (0.165, 0.080, 0.030)), (0.60, (0.390, 0.255, 0.110)), (0.98, (0.640, 0.510, 0.310)))
        return n.set(Base_Color=col, Roughness=0.16, Normal=n.bump(f(150, 3, 0.6, (1, 1, 0.10)), 0.0008, 0.35), Coat_Weight=0.8, Coat_Roughness=0.05, Subsurface_Weight=0.12, Subsurface_Scale=0.005)
    if kind == "horn":                                                                                                # yellowed, dirty in its grooves, worn at the tip
        grain = f(52, 6, 0.7)
        col = n.ramp(n.math("ADD", n.math("MULTIPLY", grain, 0.7), n.math("ADD", n.math("MULTIPLY", n.attr("M_t"), 0.30), n.math("MULTIPLY", f(9, 4), 0.20))), (0.36, (0.050, 0.030, 0.018)), (0.50, (0.215, 0.145, 0.082)), (0.70, (0.500, 0.395, 0.260)))
        col = n.mix(n.ramp(n.cells(75), (0.0, 0.55), (0.05, 0.0)), col, (0.045, 0.026, 0.016))
        col = n.mix(n.ramp(n.math("ADD", n.attr("M_t"), n.math("MULTIPLY", f(14, 4), 0.25)), (0.12, 0.85), (0.48, 0.0)), col, (0.085, 0.042, 0.036))   # still half hide where it comes out
        return n.set(Base_Color=col, Roughness=n.math("ADD", 0.24, n.math("MULTIPLY", grain, 0.30)), Normal=n.bump(f(210, 4, 0.7), 0.0010, 0.6, n.bump(grain, 0.0030, 0.7)), Subsurface_Weight=0.08, Subsurface_Scale=0.006, Coat_Weight=0.25, Coat_Roughness=0.15)
    if kind == "spit":
        return n.set(Base_Color=(0.55, 0.50, 0.42, 1), Roughness=0.05, Coat_Weight=1.0, Transmission_Weight=0.85, IOR=1.33)
    if kind == "claw":
        return n.set(Base_Color=n.ramp(f(38, 6, 0.65, (1, 1, 0.3)), (0.36, (0.020, 0.015, 0.012)), (0.56, (0.075, 0.050, 0.034)), (0.70, (0.23, 0.165, 0.11))), Roughness=n.math("ADD", 0.20, n.math("MULTIPLY", f(90), 0.25)), Normal=n.bump(f(120, 4, 0.6, (1, 1, 0.15)), 0.0012, 0.6))
    if kind == "moss":
        return n.set(Base_Color=n.ramp(f(24, 5, 0.7), (0.34, (0.020, 0.032, 0.010)), (0.52, (0.070, 0.095, 0.028)), (0.68, (0.185, 0.200, 0.085))), Roughness=0.92, Normal=n.bump(f(420, 3, 0.7), 0.0016, 0.8))
    if kind == "weed":
        return n.set(Base_Color=n.ramp(f(9, 5, 0.7), (0.38, (0.012, 0.014, 0.008)), (0.52, (0.040, 0.050, 0.018)), (0.66, (0.120, 0.092, 0.035))), Roughness=0.22, Normal=n.bump(f(200, 3, 0.6), 0.0007, 0.5), Coat_Weight=0.6)
    if kind == "shell":
        return n.set(Base_Color=n.ramp(f(130, 5, 0.7), (0.36, (0.22, 0.20, 0.155)), (0.60, (0.62, 0.59, 0.52))), Roughness=0.72, Normal=n.bump(f(240, 4, 0.7, (1, 1, 0.25)), 0.0016, 0.9))
    if kind == "mussel":
        return n.set(Base_Color=n.ramp(f(75, 5, 0.6), (0.38, (0.010, 0.012, 0.022)), (0.60, (0.055, 0.060, 0.100)), (0.72, (0.21, 0.19, 0.18))), Roughness=0.24, Normal=n.bump(f(260, 3, 0.6, (1, 1, 4)), 0.0008, 0.6), Coat_Weight=0.5)
    if kind == "float":
        return n.set(Base_Color=n.ramp(f(60, 6, 0.75), (0.34, (0.085, 0.050, 0.026)), (0.60, (0.34, 0.225, 0.125))), Roughness=0.88, Normal=n.bump(f(110, 5, 0.75), 0.0030, 0.9))
    if kind == "brass":
        old = n.ramp(f(46, 6, 0.7), (0.40, 0.0), (0.58, 1.0))
        return n.set(Base_Color=n.mix(old, (0.085, 0.052, 0.022), (0.62, 0.40, 0.15)), Metallic=1.0, Roughness=n.math("SUBTRACT", 0.50, n.math("MULTIPLY", old, 0.24)), Normal=n.bump(f(160, 4), 0.0006, 0.4))
    wave = n.t.nodes.new("ShaderNodeTexWave")                                                                          # cord, laid or braided
    wave.inputs["Scale"].default_value = 90
    n.t.links.new(n.at, wave.inputs["Vector"])
    return n.set(Base_Color=n.mix(wave.outputs[1], (0.055, 0.038, 0.026), (0.26, 0.19, 0.115)), Roughness=0.9, Normal=n.bump(wave.outputs[1], 0.0012, 0.8))
