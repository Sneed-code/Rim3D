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


SKIN = {"PorchLight": porch, "Cradle": cradle, "Undertow": undertow}


def hard(kind):
    n = N(kind)
    f = n.noise
    if kind == "nail":
        return n.set(Base_Color=n.ramp(f(60, 5, 0.6, (1, 1, 0.2)), (0.35, (0.26, 0.17, 0.105)), (0.65, (0.56, 0.42, 0.29))), Roughness=0.28, Normal=n.bump(f(190, 2, 0.5, (1, 1, 0.15)), 0.0006, 0.5))
    if kind == "tooth":
        return n.set(Base_Color=n.ramp(f(70, 5, 0.6), (0.33, (0.32, 0.20, 0.085)), (0.62, (0.76, 0.66, 0.47))), Roughness=0.16, Normal=n.bump(f(260, 3), 0.0005, 0.35), Coat_Weight=0.7)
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
