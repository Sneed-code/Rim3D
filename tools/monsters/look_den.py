"""What the dungeon monsters are made of (spider.py, mimic.py, slime.py, mindleech.py), as Blender materials: show_den.py shows them, body.py bakes them.
Scans (Poly Haven, CC0) for wood, iron and cloth; skins by rule, as in look.py."""
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, "../party_line"))
from flesh import N  # noqa: E402
import look  # noqa: E402

SCANS = os.environ.get("SCANS", "/root/work/scans")

SPIDERS = {
    # shell dark, shell light, belly dark, belly light, mark, soft joints, bristles dark and light, gloss, eye
    "widow": ((0.0045, 0.0040, 0.0048), (0.020, 0.012, 0.011), (0.0040, 0.0032, 0.0040), (0.016, 0.009, 0.010), (0.42, 0.018, 0.008), (0.060, 0.030, 0.024), ((0.010, 0.007, 0.007), (0.070, 0.045, 0.035)), 0.16, (0.004, 0.003, 0.004)),
    "huntsman": ((0.045, 0.026, 0.015), (0.150, 0.092, 0.052), (0.070, 0.045, 0.028), (0.210, 0.150, 0.095), (0.020, 0.011, 0.007), (0.190, 0.120, 0.080), ((0.060, 0.036, 0.020), (0.380, 0.280, 0.180)), 0.46, (0.010, 0.006, 0.004)),
    "pale": ((0.300, 0.215, 0.150), (0.560, 0.450, 0.340), (0.330, 0.255, 0.215), (0.620, 0.540, 0.450), (0.270, 0.095, 0.085), (0.560, 0.300, 0.230), ((0.260, 0.180, 0.120), (0.700, 0.600, 0.480)), 0.24, (0.34, 0.30, 0.28)),
}
# The same bodies in other colours (`body.py --coats`): a grey one of old stone, one with hot-iron bands, and a black widow bleached like bone.
SPIDERS["ash"] = ((0.030, 0.031, 0.034), (0.135, 0.135, 0.140), (0.055, 0.055, 0.060), (0.230, 0.225, 0.220), (0.012, 0.012, 0.014), (0.200, 0.150, 0.140), ((0.040, 0.040, 0.044), (0.420, 0.410, 0.400)), 0.48, (0.006, 0.006, 0.008))
SPIDERS["ember"] = ((0.010, 0.007, 0.006), (0.050, 0.030, 0.022), (0.014, 0.009, 0.008), (0.060, 0.034, 0.024), (0.480, 0.120, 0.020), (0.520, 0.150, 0.030), ((0.014, 0.009, 0.008), (0.480, 0.170, 0.050)), 0.40, (0.010, 0.004, 0.003))
SPIDERS["bone"] = ((0.200, 0.165, 0.120), (0.480, 0.420, 0.330), (0.230, 0.190, 0.145), (0.560, 0.500, 0.400), (0.200, 0.030, 0.016), (0.300, 0.190, 0.130), ((0.120, 0.080, 0.050), (0.520, 0.440, 0.330)), 0.20, (0.030, 0.006, 0.005))
LACQUER = ("widow", "bone")


def shell(kind):
    dark, light, bd, bl, mark, joint, _, gloss, _ = SPIDERS[kind]
    n = N("skin")
    dim = lambda c, k: tuple(x * k for x in c)
    big, mid, small = n.noise(4.5, 5, 0.62), n.noise(19, 6, 0.68), n.noise(80, 5, 0.7)
    base = n.mix(n.ramp(mid, (0.34, 0.0), (0.68, 1.0)), dark, light)
    base = n.mix(n.ramp(big, (0.42, 0.0), (0.66, 0.65)), base, dim(light, 0.75))
    band = n.ramp(n.noise(7.5, 4, 0.6), (0.46, 0.0), (0.56, 1.0))                                             # legs are banded, not evenly
    if kind not in LACQUER:
        base = n.mix(n.math("MULTIPLY", n.math("MULTIPLY", n.attr("M_leg"), band), 0.70), base, dim(dark, 0.5))
    belly = n.mix(n.ramp(mid, (0.36, 0.0), (0.66, 1.0)), bd, bl)
    belly = n.mix(n.ramp(n.noise(33, 5, 0.75), (0.52, 0.0), (0.62, 0.7)), belly, dim(bd, 0.5))
    ragged = n.math("MULTIPLY", n.attr("M_stripe" if kind not in LACQUER else "M_under"), n.ramp(n.noise(15, 5, 0.7), (0.36, 0.25), (0.54, 1.0)))
    belly = n.mix(n.ramp(ragged, (0.30, 0.0), (0.62, 0.92)), belly, n.mix(small, dim(mark, 0.6), dim(mark, 1.3)))
    base = n.mix(n.attr("M_belly"), base, belly)
    base = n.mix(n.math("MULTIPLY", n.attr("M_dimple"), 0.7), base, dim(bd, 0.4))
    base = n.mix(n.math("MULTIPLY", n.attr("M_jaw"), 0.75), base, n.mix(mid, dim(dark, 0.6), n.mix(0.25, light, mark)))
    base = n.mix(n.ramp(n.attr("M_joint"), (0.35, 0.0), (0.85, 0.90)), base, n.mix(small, dim(joint, 0.45), joint))
    base = n.mix(n.math("MULTIPLY", n.attr("M_lung"), 0.6), base, dim(joint, 0.8))
    fuzz = None
    if kind not in LACQUER and kind != "pale":                                                                # short hair lies down along its legs and all over it, in tufts
        lies = n.noise(95, 5, 0.75, (1.0, 1.0, 0.16))
        tufts = n.math("ADD", n.math("MULTIPLY", lies, 0.75), n.math("MULTIPLY", n.noise(210, 4, 0.8, (1.0, 1.0, 0.30)), 0.40))
        fuzz = n.ramp(tufts, (0.40, 0.0), (0.72, 1.0))
        base = n.mix(n.ramp(tufts, (0.40, 0.80), (0.56, 0.0)), base, dim(dark, 0.45))
        base = n.mix(n.ramp(tufts, (0.60, 0.0), (0.74, 0.70)), base, dim(light, 1.55))
        rings = n.math("MULTIPLY", n.math("MULTIPLY", n.attr("M_leg"), n.ramp(n.math("ADD", band, n.math("MULTIPLY", small, 0.35)), (0.55, 0.0), (0.80, 1.0))), 0.72)
        base = n.mix(rings, base, n.mix(fuzz, dim(dark, 0.30), dim(dark, 1.1)))
        base = n.mix(n.math("MULTIPLY", n.attr("M_jaw"), n.ramp(n.noise(12, 6, 0.75, (1.0, 1.0, 0.35)), (0.44, 0.0), (0.60, 0.75))), base, dim(dark, 0.35))
    if kind == "pale":                                                                                        # its insides show through
        vein = n.ramp(n.cells(16), (0.0, 0.75), (0.05, 0.0))
        base = n.mix(n.math("MULTIPLY", vein, n.math("ADD", 0.3, n.math("MULTIPLY", n.attr("M_belly"), 0.6))), base, dim(mark, 0.8))
    base = n.mix(n.math("MULTIPLY", n.attr("M_socket"), 0.7), base, dim(dark, 0.35))
    z = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]
    dust = n.ramp(n.math("SUBTRACT", n.math("ADD", 0.35, n.math("MULTIPLY", n.noise(22, 6), 0.6)), n.math("MULTIPLY", z, 2.6)), (0.15, 0.0), (0.60, 0.75))
    base = n.mix(dust, base, (0.115, 0.088, 0.062))
    lac = 0.35 if kind in LACQUER else 1.0
    fine = n.bump(n.cells(310), 0.0010, 0.45 * lac)
    fine = n.bump(n.noise(150, 5, 0.7), 0.0016, 0.5 * lac, fine)
    fine = n.bump(n.noise(48, 5, 0.65), 0.0035, 0.35 * lac, fine)
    if fuzz is not None:
        fine = n.bump(fuzz, 0.0030, 0.75, fine)
    rough = n.math("ADD", gloss, n.math("MULTIPLY", n.math("ADD", small, mid), 0.17))
    rough = n.math("ADD", rough, n.math("ADD", n.math("MULTIPLY", dust, 0.35), n.math("MULTIPLY", n.attr("M_belly"), 0.05 if kind in LACQUER else 0.12)))
    n.p.subsurface_method = "RANDOM_WALK"
    return n.set(Base_Color=base, Roughness=rough, Normal=fine, Subsurface_Weight=0.45 if kind == "pale" else 0.08, Subsurface_Radius=(1.0, 0.45, 0.28), Subsurface_Scale=0.02 if kind == "pale" else 0.006,
                 Coat_Weight=0.85 if kind in LACQUER else 0.05, Coat_Roughness=0.07)


def bristle(kind):
    a, b = SPIDERS[kind][6]
    n = N("bristle")
    t = n.attr("M_t")
    col = n.mix(n.ramp(n.math("ADD", n.math("MULTIPLY", t, 0.75), n.math("MULTIPLY", n.attr("M_one"), 0.5)), (0.35, 0.0), (0.95, 1.0)), a, b)
    return n.set(Base_Color=col, Roughness=0.42, Specular_IOR_Level=0.6)


def bead(kind):
    c = SPIDERS[kind][8]
    n = N("bead")
    return n.set(Base_Color=n.mix(n.noise(60), c, tuple(x * 2.2 for x in c)), Roughness=0.06, Coat_Weight=1.0, Coat_Roughness=0.02)


def fang_black(kind=""):
    n = N("fang_long")
    g = n.noise(60, 5, 0.65, (1, 1, 0.25))
    return n.set(Base_Color=n.ramp(g, (0.35, (0.008, 0.005, 0.005)), (0.62, (0.050, 0.018, 0.013)), (0.80, (0.16, 0.06, 0.035))), Roughness=0.20, Normal=n.bump(g, 0.0010, 0.4), Coat_Weight=0.5, Coat_Roughness=0.06)


# ---------------------------------------------------------------- scans on parts that carry their own place on the sheet (M_u, M_v in metres)
def scan(n, name, metres, what=("diff", "rough", "nor", "disp"), turn=False):
    m = n.math
    u, v = m("DIVIDE", n.attr("M_u"), metres), m("DIVIDE", n.attr("M_v"), metres)
    at = n.new("ShaderNodeCombineXYZ", X=v if turn else u, Y=u if turn else v).outputs[0]
    out = {}
    for w in what:
        t = n.new("ShaderNodeTexImage", Vector=at)
        t.image = bpy.data.images.load(f"{SCANS}/{name}_{w}.jpg", check_existing=True)
        if w != "diff":
            t.image.colorspace_settings.name = "Non-Color"
        out[w] = t.outputs[0]
    return out


# ---------------------------------------------------------------- the mimic
def turned_bump(n, tex, far, strength, normal=None):
    return n.bump(tex, far, strength, normal)


def board(kind=""):
    """Old oak that was looked after once: scan along the grain, darker towards ends and joints, handled smooth at the rim, mud at the foot."""
    n = N("board")
    m = n.math
    a, b = scan(n, "rough_wood", 0.62, turn=True), scan(n, "dark_wood", 0.80, ("diff", "disp"))
    base = n.mix(0.40, a["diff"], b["diff"], "MULTIPLY")
    base = n.mix(0.72, base, n.mix(n.attr("M_one"), (0.175, 0.098, 0.050), (0.300, 0.185, 0.100)), "MULTIPLY")
    base = n.mix(1.0, base, (3.1, 2.7, 2.35), "MULTIPLY")
    base = n.mix(n.ramp(n.noise(9, 5, 0.65), (0.45, 0.0), (0.72, 0.55)), base, (0.030, 0.018, 0.011))
    base = n.mix(n.ramp(a["disp"], (0.10, 0.85), (0.42, 0.0)), base, (0.012, 0.008, 0.006))
    z = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]
    mud = n.ramp(m("SUBTRACT", m("ADD", 1.02, m("MULTIPLY", n.noise(17, 6), 0.55)), m("MULTIPLY", z, 2.2)), (0.25, 0.0), (0.65, 0.75))
    base = n.mix(mud, base, (0.075, 0.053, 0.034))
    fine = n.bump(a["disp"], 0.0060, 0.9)
    fine = n.bump(b["disp"], 0.0012, 0.5, fine)
    rough = m("ADD", 0.36, m("MULTIPLY", a["rough"], 0.36))
    return n.set(Base_Color=base, Roughness=rough, Normal=fine, Coat_Weight=0.10, Coat_Roughness=0.3)


def iron(kind=""):
    """Hammered black iron: bright where hands and edges rub, rust in its corners and round each nail."""
    n = N("iron")
    m = n.math
    a = scan(n, "rust_coarse_01", 0.55)
    ham = n.cells(46, "F1")
    rust = n.ramp(m("ADD", n.noise(13, 6, 0.72), m("MULTIPLY", n.attr("M_one"), 0.10)), (0.47, 0.0), (0.66, 0.95))
    metal = n.mix(n.noise(60, 5, 0.7), (0.050, 0.047, 0.045), (0.165, 0.158, 0.150))
    base = n.mix(rust, metal, n.mix(1.0, a["diff"], (0.62, 0.52, 0.46), "MULTIPLY"))
    fine = n.bump(ham, 0.0030, 0.35)
    fine = n.bump(n.noise(110, 5, 0.75), 0.0014, m("ADD", 0.2, m("MULTIPLY", rust, 0.7)), fine)
    fine = n.bump(a["disp"], 0.0016, 0.5, fine)
    return n.set(Base_Color=base, Metallic=m("SUBTRACT", 0.95, m("MULTIPLY", rust, 0.85)), Roughness=m("ADD", 0.34, m("ADD", m("MULTIPLY", rust, 0.42), m("MULTIPLY", n.noise(85, 4), 0.16))), Normal=fine)


def painted(kind=""):
    """The colony's crate: dull green paint over steel, scraped to primer where crates knock each other, rust run down from its bolts."""
    n = N("panel")
    m = n.math
    a, b = scan(n, "green_metal_rust", 1.1), scan(n, "rusty_metal_04", 0.9)
    chip = n.ramp(m("ADD", n.noise(7, 7, 0.78), m("MULTIPLY", n.noise(55, 4, 0.7), 0.16)), (0.635, 0.0), (0.665, 1.0))
    base = n.mix(1.0, a["diff"], (0.95, 0.90, 0.70), "MULTIPLY")
    base = n.mix(n.ramp(n.noise(5, 5), (0.40, 0.0), (0.70, 0.5)), base, (0.055, 0.062, 0.040))
    base = n.mix(chip, base, n.mix(1.0, b["diff"], (0.55, 0.42, 0.36), "MULTIPLY"))
    drip = n.ramp(n.noise(26, 5, 0.7, (1.0, 1.0, 0.07)), (0.55, 0.0), (0.70, 0.55))
    base = n.mix(drip, base, (0.095, 0.040, 0.018))
    z = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]
    mud = n.ramp(m("SUBTRACT", m("ADD", 1.02, m("MULTIPLY", n.noise(17, 6), 0.55)), m("MULTIPLY", z, 2.2)), (0.25, 0.0), (0.65, 0.75))
    base = n.mix(mud, base, (0.090, 0.066, 0.042))
    fine = n.bump(a["disp"], 0.0012, 0.4)
    fine = n.bump(chip, 0.0010, -0.5, fine)
    fine = n.bump(n.noise(190, 4, 0.7), 0.0006, 0.4, fine)
    return n.set(Base_Color=base, Metallic=m("MULTIPLY", chip, 0.35), Roughness=m("ADD", 0.42, m("ADD", m("MULTIPLY", chip, 0.25), m("MULTIPLY", n.noise(40, 5), 0.18))), Normal=fine)


def mouth(kind=""):
    """Wet red inside, going to grey hide on the legs, which have been folded in the dark for years."""
    n = N("skin")
    m = n.math
    big, mid, small = n.noise(4.2, 5, 0.62), n.noise(16, 6, 0.68), n.noise(60, 5, 0.7)
    ins = n.ramp(n.attr("M_in"), (0.25, 0.0), (0.75, 1.0))
    raw = n.mix(n.ramp(mid, (0.32, 0.0), (0.68, 1.0)), (0.072, 0.011, 0.014), (0.260, 0.052, 0.048))
    raw = n.mix(n.ramp(big, (0.44, 0.0), (0.66, 0.6)), raw, (0.185, 0.075, 0.088))
    raw = n.mix(m("MULTIPLY", n.attr("M_vein"), 0.75), raw, (0.055, 0.008, 0.022))
    raw = n.mix(m("MULTIPLY", n.attr("M_bump"), 0.65), raw, (0.360, 0.150, 0.120))
    raw = n.mix(n.ramp(n.attr("M_gum"), (0.35, 0.0), (0.85, 0.75)), raw, n.mix(small, (0.130, 0.024, 0.030), (0.340, 0.105, 0.098)))
    raw = n.mix(n.ramp(n.attr("M_tongue"), (0.35, 0.0), (0.70, 0.95)), raw, n.mix(n.ramp(n.noise(110, 4), (0.36, 0.0), (0.64, 1.0)), (0.150, 0.030, 0.050), (0.400, 0.150, 0.150)))
    raw = n.mix(n.ramp(n.attr("M_throat"), (0.45, 0.0), (0.95, 0.92)), raw, (0.018, 0.002, 0.003))
    raw = n.mix(n.ramp(n.attr("M_lids"), (0.30, 0.0), (0.80, 0.80)), raw, n.mix(small, (0.130, 0.045, 0.040), (0.330, 0.170, 0.130)))
    hide = n.mix(n.ramp(mid, (0.34, 0.0), (0.66, 1.0)), (0.072, 0.046, 0.034), (0.225, 0.155, 0.112))
    hide = n.mix(n.ramp(big, (0.42, 0.0), (0.64, 0.6)), hide, (0.140, 0.075, 0.065))
    hide = n.mix(n.ramp(n.noise(28, 4, 0.7, (1, 1, 0.3)), (0.50, 0.0), (0.66, 0.65)), hide, (0.035, 0.022, 0.016))
    hide = n.mix(m("MULTIPLY", n.attr("M_red"), 0.5), hide, (0.210, 0.060, 0.045))
    base = n.mix(ins, hide, raw)
    fine = n.bump(n.cells(260), 0.0010, 0.5)
    fine = n.bump(n.noise(130, 5, 0.7), 0.0018, 0.5, fine)
    fine = n.bump(n.noise(42, 5, 0.66), 0.0050, 0.45, fine)
    rough = m("SUBTRACT", m("ADD", 0.46, m("MULTIPLY", small, 0.22)), m("MULTIPLY", ins, 0.38))
    n.p.subsurface_method = "RANDOM_WALK"
    return n.set(Base_Color=base, Roughness=rough, Normal=fine, Subsurface_Weight=0.22, Subsurface_Radius=(1.0, 0.3, 0.18), Subsurface_Scale=0.010, Coat_Weight=m("MULTIPLY", ins, 0.95), Coat_Roughness=0.08)


def mimic_part(kind, part):
    import look
    if part == "skin":
        return mouth()
    if part in ("board", "splinter") and kind == "chest":
        return board()
    if part in ("panel", "splinter"):
        return painted()
    if part in ("iron", "edge"):
        return iron()
    if part == "ring":
        return look_plain_iron()
    if part == "dark":
        n = N("dark")
        return n.set(Base_Color=n.mix(n.noise(90), (0.004, 0.003, 0.003), (0.012, 0.010, 0.009)), Roughness=0.8)
    if part == "eye":
        return look.eye("bog" if kind == "chest" else "ash")
    return look.hard(part)


def look_plain_iron():
    n = N("ring")
    g = n.noise(70, 6, 0.72)
    r = n.ramp(n.noise(21, 5, 0.7), (0.46, 0.0), (0.62, 0.9))
    return n.set(Base_Color=n.mix(r, n.mix(g, (0.045, 0.042, 0.040), (0.190, 0.180, 0.170)), n.mix(g, (0.060, 0.022, 0.010), (0.200, 0.085, 0.035))), Metallic=n.math("SUBTRACT", 0.95, n.math("MULTIPLY", r, 0.85)),
                 Roughness=n.math("ADD", 0.34, n.math("MULTIPLY", r, 0.4)), Normal=n.bump(g, 0.0012, 0.5))


# ---------------------------------------------------------------- slimes
SLIMES = {
    # what light it lets through a metre of it, how much it takes away, how cloudy, how it bends light
    "cube": ((0.50, 0.93, 0.58), 0.70, 0.06, 1.20),
    "ooze": ((0.86, 0.72, 0.16), 2.6, 0.35, 1.28),
    # other colours of the same bodies
    "amber": ((0.96, 0.62, 0.20), 0.80, 0.08, 1.22),
    "rose": ((0.92, 0.36, 0.42), 2.4, 0.35, 1.28),
    "blue": ((0.24, 0.58, 0.92), 2.2, 0.30, 1.28),
}


def jelly(kind):
    """Clear all through and wet outside. Its colour is depth: thin at the edges, deep in the middle; dust and grit sit on its foot."""
    tint, take, cloud, ior = SLIMES[kind]
    n = N("skin")
    m = n.math
    low = m("MULTIPLY", n.ramp(n.attr("M_low"), (0.45, 0.0), (1.0, 1.0)), n.ramp(n.noise(26, 6, 0.75), (0.52, 0.0), (0.70, 0.70)))
    fine = n.bump(n.noise(9, 4, 0.55), 0.010, 0.30)
    fine = n.bump(n.noise(48, 4, 0.6), 0.0016, 0.25, fine)
    n.set(Base_Color=n.mix(n.ramp(low, (0.0, 0.0), (0.12, 1.0)), (1.0, 1.0, 1.0), (0.085, 0.066, 0.042)), Roughness=m("ADD", 0.02, m("ADD", m("MULTIPLY", low, 0.5), m("MULTIPLY", n.noise(14, 5), 0.05))), IOR=ior, Transmission_Weight=m("SUBTRACT", 1.0, m("MULTIPLY", low, 0.8)),
          Normal=fine, Coat_Weight=0.6, Coat_Roughness=0.02, Coat_IOR=1.4)
    a = n.new("ShaderNodeVolumeAbsorption", Color=(*tint, 1), Density=take)
    b = n.new("ShaderNodeVolumeScatter", Color=(*tint, 1), Density=cloud, Anisotropy=0.35)
    s = n.t.nodes.new("ShaderNodeAddShader")
    n.t.links.new(a.outputs[0], s.inputs[0]), n.t.links.new(b.outputs[0], s.inputs[1])
    out = next(q for q in n.t.nodes if q.type == "OUTPUT_MATERIAL")
    n.t.links.new(s.outputs[0], out.inputs["Volume"])
    # light gets in to what hangs inside: for shadows it is stained glass
    clear, path, pick = n.new("ShaderNodeBsdfTransparent", Color=(*[0.45 + 0.5 * x for x in tint], 1)), n.t.nodes.new("ShaderNodeLightPath"), n.t.nodes.new("ShaderNodeMixShader")
    n.t.links.new(path.outputs["Is Shadow Ray"], pick.inputs[0]), n.t.links.new(n.p.outputs[0], pick.inputs[1]), n.t.links.new(clear.outputs[0], pick.inputs[2]), n.t.links.new(pick.outputs[0], out.inputs["Surface"])
    return n.m


def jelly_sheet(kind):
    """The same for the game's sheets, where light can't be followed: its colour, and what sits on it. The game's own glass does the rest (`slot 0`)."""
    tint = SLIMES[kind][0]
    n = N("skin")
    m = n.math
    low = m("MULTIPLY", n.ramp(n.attr("M_low"), (0.45, 0.0), (1.0, 1.0)), n.ramp(n.noise(26, 6, 0.75), (0.52, 0.0), (0.70, 0.70)))
    base = n.mix(n.ramp(n.noise(5, 5, 0.65), (0.34, 0.0), (0.66, 1.0)), tuple(x * 0.55 for x in tint), tint)
    base = n.mix(n.ramp(n.cells(9), (0.0, 0.45), (0.10, 0.0)), base, tuple(min(1, x * 1.25 + 0.05) for x in tint))      # thicker threads in it
    fine = n.bump(n.noise(9, 4, 0.55), 0.010, 0.30)
    fine = n.bump(n.noise(48, 4, 0.6), 0.0016, 0.25, fine)
    fine = n.bump(n.ramp(n.cells(34), (0.0, 1.0), (0.22, 0.0)), 0.0020, 0.35, fine)                    # blisters
    return n.set(Base_Color=n.mix(low, base, (0.085, 0.066, 0.042)), Roughness=m("ADD", 0.05, m("ADD", m("MULTIPLY", low, 0.5), m("MULTIPLY", n.noise(14, 5), 0.07))), Normal=fine)


def tar_sheet():
    """Tar: black right through and wet as glass, brown only where it is stretched thin, with oil on it that turns colours, and what it has rolled over stuck to it."""
    n = N("skin")
    m = n.math
    low = n.attr("M_low")
    thin = n.ramp(n.noise(7, 6, 0.7), (0.54, 0.0), (0.72, 1.0))
    base = n.mix(n.math("MULTIPLY", thin, 0.7), (0.0055, 0.0048, 0.0046), (0.034, 0.019, 0.010))
    film = n.noise(3.2, 7, 0.62)                                              # oil: bands of colour, faint, in pools
    oil = n.mix(n.ramp(film, (0.40, 0.0), (0.47, 1.0)), (0.010, 0.020, 0.036), (0.034, 0.012, 0.034))
    oil = n.mix(n.ramp(film, (0.49, 0.0), (0.55, 1.0)), oil, (0.036, 0.028, 0.008))
    base = n.mix(m("MULTIPLY", n.ramp(n.noise(2.3, 4, 0.5), (0.50, 0.0), (0.62, 1.0)), 0.55), base, oil)
    crust = m("MULTIPLY", n.ramp(n.noise(11, 8, 0.78), (0.53, 0.0), (0.60, 1.0)), m("ADD", 0.45, m("MULTIPLY", low, 0.55)))       # dried on: dull, cracked
    crack = m("MULTIPLY", n.ramp(n.cells(23), (0.0, 1.0), (0.06, 0.0)), n.ramp(n.noise(6, 4), (0.45, 0.0), (0.6, 1.0)))
    base = n.mix(crust, base, n.mix(n.noise(70, 6, 0.7), (0.016, 0.013, 0.011), (0.066, 0.054, 0.042)))
    base = n.mix(m("MULTIPLY", crust, crack), base, (0.004, 0.003, 0.003))
    grit = m("MULTIPLY", n.ramp(n.noise(210, 4, 0.6), (0.60, 0.0), (0.66, 1.0)), m("ADD", 0.12, m("MULTIPLY", low, 0.88)))        # sand and bits of leaf, most at its foot
    base = n.mix(grit, base, n.mix(n.noise(60, 3), (0.100, 0.075, 0.046), (0.230, 0.185, 0.125)))
    dull = m("ADD", m("MULTIPLY", crust, 0.52), m("MULTIPLY", grit, 0.35))
    fine = n.bump(n.noise(9, 4, 0.55), 0.010, 0.30)
    fine = n.bump(n.noise(46, 5, 0.6), 0.0022, 0.35, fine)
    fine = n.bump(n.ramp(n.noise(38, 2, 0.4), (0.66, 0.0), (0.74, 1.0)), 0.0035, 0.5, fine)            # gas comes up in it and stands as blisters, here and there
    fine = n.bump(m("MULTIPLY", crust, m("SUBTRACT", 1.0, crack)), 0.0022, 0.6, fine)
    fine = n.bump(grit, 0.0018, 0.7, fine)
    return n.set(Base_Color=base, Roughness=m("ADD", m("ADD", 0.055, dull), m("MULTIPLY", n.noise(14, 5), 0.07)), Normal=fine)


def slime_part(kind, part):
    n = N(part)
    m = n.math
    if part == "skin":
        n.m.name = "old"
        return tar_sheet() if kind == "tar" else jelly(kind)
    if part == "oldbone":                                                   # eaten clean and etched: pits where the marrow shows
        pit = n.ramp(n.noise(95, 5, 0.75), (0.36, 1.0), (0.46, 0.0))
        base = n.mix(n.ramp(n.noise(15, 6, 0.7), (0.32, 0.0), (0.68, 1.0)), (0.30, 0.205, 0.115), (0.72, 0.62, 0.46))
        base = n.mix(m("MULTIPLY", pit, 0.75), base, (0.115, 0.065, 0.035))
        base = n.mix(m("MULTIPLY", n.attr("M_one"), 0.35), base, (0.38, 0.32, 0.20))
        wet = 0.42
        if kind == "tar":                                                   # brown with years in it, black in every hollow, and tar still running down it
            base = n.mix(0.55, base, (0.150, 0.075, 0.028))
            run = n.ramp(n.noise(17, 6, 0.72), (0.44, 0.0), (0.53, 1.0))
            base = n.mix(run, base, (0.0055, 0.0048, 0.0046))
            wet = m("SUBTRACT", 0.40, m("MULTIPLY", run, 0.32))
        return n.set(Base_Color=base, Roughness=wet, Normal=n.bump(pit, 0.0015, -0.6, n.bump(n.noise(40, 6, 0.7), 0.003, 0.5)), Subsurface_Weight=0.1, Subsurface_Scale=0.004)
    if part == "steel":
        rust = n.ramp(n.noise(24, 6, 0.75), (0.42, 0.0), (0.60, 1.0))
        return n.set(Base_Color=n.mix(rust, (0.36, 0.35, 0.34), n.mix(n.noise(120), (0.075, 0.026, 0.012), (0.23, 0.095, 0.040))), Metallic=m("SUBTRACT", 1.0, m("MULTIPLY", rust, 0.9)), Roughness=m("ADD", 0.28, m("MULTIPLY", rust, 0.45)), Normal=n.bump(n.noise(130, 5, 0.75), 0.0012, m("ADD", 0.1, m("MULTIPLY", rust, 0.7))))
    if part == "coin":
        old = n.ramp(n.noise(150, 5, 0.7), (0.42, 0.0), (0.60, 1.0))
        return n.set(Base_Color=n.mix(old, (0.10, 0.12, 0.07), (0.70, 0.48, 0.18)), Metallic=m("ADD", 0.2, m("MULTIPLY", old, 0.8)), Roughness=0.35, Normal=n.bump(n.noise(500, 3), 0.0006, 0.6))
    if part == "grip":
        return n.set(Base_Color=n.mix(n.noise(80), (0.030, 0.016, 0.010), (0.11, 0.060, 0.034)), Roughness=0.6, Normal=n.bump(n.noise(200), 0.001, 0.5))
    return n.set(Base_Color=(1, 1, 1, 1), Roughness=0.0, IOR=0.82, Transmission_Weight=1.0)      # bubble: air inside slime


# ---------------------------------------------------------------- the mindleech
LEECH = {
    # skin dark, skin light, deep fold, feeler, spots; cloth of robe, mantle, thread; its eye
    "thinker": ((0.075, 0.050, 0.082), (0.235, 0.170, 0.225), (0.040, 0.014, 0.034), (0.205, 0.095, 0.135), (0.030, 0.016, 0.034), (0.030, 0.012, 0.034), (0.016, 0.014, 0.022), (0.62, 0.42, 0.17), ((0.25, 0.10, 0.012), (0.62, 0.34, 0.05), (0.95, 0.72, 0.25))),
    "elder": ((0.150, 0.140, 0.120), (0.400, 0.370, 0.310), (0.070, 0.045, 0.040), (0.290, 0.190, 0.160), (0.090, 0.060, 0.045), (0.070, 0.008, 0.010), (0.022, 0.012, 0.012), (0.66, 0.50, 0.24), ((0.20, 0.16, 0.25), (0.50, 0.45, 0.60), (0.85, 0.80, 0.95))),
    "husk": ((0.060, 0.085, 0.080), (0.200, 0.255, 0.220), (0.030, 0.035, 0.040), (0.150, 0.150, 0.130), (0.030, 0.040, 0.035), (0.050, 0.040, 0.030), (0.030, 0.027, 0.022), (0.30, 0.24, 0.13), ((0.06, 0.16, 0.04), (0.22, 0.42, 0.10), (0.55, 0.75, 0.30))),
}
LEECH["ivory"] = ((0.290, 0.250, 0.220), (0.620, 0.560, 0.500), (0.110, 0.045, 0.045), (0.460, 0.270, 0.240), (0.160, 0.080, 0.070), (0.180, 0.165, 0.140), (0.090, 0.012, 0.014), (0.66, 0.50, 0.24), ((0.20, 0.012, 0.02), (0.55, 0.05, 0.06), (0.90, 0.30, 0.20)))


def leech_skin(kind):
    dark, light, deep, feeler, spot = LEECH[kind][:5]
    n = N("skin")
    m = n.math
    dim = lambda c, k: tuple(x * k for x in c)
    big, mid, small = n.noise(7, 5, 0.62), n.noise(30, 6, 0.68), n.noise(120, 5, 0.7)
    base = n.mix(n.ramp(mid, (0.32, 0.0), (0.68, 1.0)), dark, light)
    base = n.mix(n.ramp(big, (0.44, 0.0), (0.64, 0.6)), base, dim(feeler, 0.9))
    base = n.mix(n.ramp(n.noise(75, 4, 0.7), (0.57, 0.0), (0.66, 0.75)), base, spot)
    base = n.mix(m("MULTIPLY", n.attr("M_vein"), 0.5), base, (0.070, 0.035, 0.085))
    base = n.mix(m("MULTIPLY", n.attr("M_crease"), 0.75), base, deep)
    f = n.mix(n.ramp(small, (0.36, 0.0), (0.64, 1.0)), dim(feeler, 0.55), feeler)
    f = n.mix(n.ramp(mid, (0.50, 0.0), (0.66, 0.6)), f, dark)
    f = n.mix(m("MULTIPLY", n.attr("M_under"), 0.70), f, n.mix(small, (0.30, 0.13, 0.13), (0.50, 0.29, 0.26)))
    base = n.mix(n.attr("M_feel"), base, f)
    base = n.mix(n.ramp(n.attr("M_mouth"), (0.45, 0.0), (0.9, 0.9)), base, (0.055, 0.010, 0.014))
    base = n.mix(n.ramp(n.attr("M_lids"), (0.35, 0.0), (0.85, 0.75)), base, n.mix(small, dim(deep, 0.8), dim(feeler, 0.9)))
    base = n.mix(m("MULTIPLY", n.attr("M_red"), 0.35), base, dim(feeler, 1.1))
    fine = n.bump(n.cells(700), 0.0005, 0.5)
    fine = n.bump(n.noise(330, 4, 0.7), 0.0007, 0.5, fine)
    fine = n.bump(n.noise(95, 5, 0.66), 0.0018, 0.45, fine)
    wet = m("ADD", m("MULTIPLY", n.attr("M_feel"), 0.55), m("MULTIPLY", n.attr("M_head"), n.ramp(n.noise(12, 5, 0.7), (0.34, 0.15), (0.60, 0.45))))
    n.p.subsurface_method = "RANDOM_WALK"
    return n.set(Base_Color=base, Roughness=m("SUBTRACT", m("ADD", 0.50, m("MULTIPLY", small, 0.16)), m("MULTIPLY", wet, 0.34)), Normal=fine, Subsurface_Weight=0.32, Subsurface_Radius=(1.0, 0.38, 0.35), Subsurface_Scale=0.006, Coat_Weight=m("MULTIPLY", wet, 0.9), Coat_Roughness=0.09)


def fabric(kind, dye, name, metres, sheen=0.35, thread=None, rough=0.75):
    """Real weave under its dye, thread along the hem and edges, dust and mud where it drags."""
    n = N(name)
    m = n.math
    t = scan(n, "velour_velvet" if name == "robe" else "rough_linen", metres)
    tone = n.ramp(n.noise(6, 6, 0.7), (0.30, 0.60), (0.70, 1.35))
    base = n.mix(1.0, dye, tone, "MULTIPLY")
    gray = n.new("ShaderNodeRGBToBW", Color=t["diff"]).outputs[0]
    base = n.mix(1.0, base, n.ramp(gray, (0.10, 0.45), (0.55, 1.6)), "MULTIPLY")
    base = n.mix(n.ramp(n.noise(11, 6, 0.75), (0.56, 0.0), (0.70, 0.45)), base, tuple(min(1, x * 2.4 + 0.012) for x in dye))      # worn where it rubs
    fine = n.bump(t["disp"], 0.0012, 0.8)
    fine = n.bump(n.noise(60, 5, 0.65), 0.0018, 0.30, fine)
    metal = 0.0
    if name in ("mantle", "robe"):                                         # woven into it, seen where the light lies along it: ropes of feelers, and eyes between them
        u, v = n.attr("M_u"), n.attr("M_v")
        wave = m("MULTIPLY", m("SINE", m("MULTIPLY", v, 46.0)), 0.022)
        rope = m("ABSOLUTE", m("SINE", m("MULTIPLY", m("ADD", u, wave), 46.0)))
        cross = m("ABSOLUTE", m("SINE", m("MULTIPLY", m("SUBTRACT", u, wave), 46.0)))
        woven = m("MAXIMUM", n.ramp(rope, (0.10, 1.0), (0.20, 0.0)), n.ramp(cross, (0.10, 1.0), (0.20, 0.0)))
        seed = m("MULTIPLY", m("ABSOLUTE", m("COSINE", m("MULTIPLY", u, 46.0))), m("ABSOLUTE", m("COSINE", m("MULTIPLY", v, 46.0))))
        woven = m("MULTIPLY", m("MAXIMUM", woven, n.ramp(seed, (0.86, 0.0), (0.92, 1.0))), n.ramp(n.noise(9, 5, 0.7), (0.36, 0.15), (0.58, 1.0)))
        base = n.mix(m("MULTIPLY", woven, 0.55 if name == "mantle" else 0.35), base, tuple(min(1, x * 3.2 + 0.010) for x in dye))
        fine = n.bump(woven, 0.0007, 0.7, fine)
        rough = m("SUBTRACT", rough, m("MULTIPLY", woven, 0.22))
        seam = n.ramp(m("ABSOLUTE", m("SUBTRACT", m("FRACT", m("MULTIPLY", u, 2.35)), 0.5)), (0.004, 1.0), (0.012, 0.0))      # sewn together from widths of cloth
        fine = n.bump(seam, 0.0025, 0.9, fine)
        base = n.mix(m("MULTIPLY", seam, 0.7), base, tuple(x * 0.3 for x in dye))
    if thread:
        u, v = n.attr("M_u"), n.attr("M_v")
        edge = m("MAXIMUM", n.attr("M_hem"), n.attr("M_edge"))
        band = n.ramp(edge, (0.30, 0.0), (0.34, 1.0), (0.90, 1.0), (0.94, 0.0))
        # a running line of hooked strokes, wound like the creature's own feelers, between two cords
        s1 = m("SINE", m("ADD", m("MULTIPLY", m("ADD", u, v), 170.0), m("MULTIPLY", m("SINE", m("MULTIPLY", m("SUBTRACT", u, v), 120.0)), 1.9)))
        s2 = m("SINE", m("ADD", m("MULTIPLY", m("SUBTRACT", u, v), 260.0), m("MULTIPLY", m("SINE", m("MULTIPLY", m("ADD", u, v), 95.0)), 2.4)))
        fig = n.ramp(m("MULTIPLY", s1, s2), (0.10, 0.0), (0.24, 1.0))
        cords = m("MAXIMUM", n.ramp(edge, (0.28, 0.0), (0.31, 1.0), (0.37, 1.0), (0.40, 0.0)), n.ramp(edge, (0.84, 0.0), (0.87, 1.0), (0.93, 1.0), (0.96, 0.0)))
        sewn = m("MULTIPLY", m("MAXIMUM", m("MULTIPLY", band, fig), cords), n.ramp(n.noise(40, 5, 0.75), (0.34, 0.0), (0.46, 1.0)))
        base = n.mix(sewn, base, n.mix(n.noise(300, 3), tuple(x * 0.40 for x in thread), thread))
        fine = n.bump(sewn, 0.0016, 0.8, fine)
        metal = m("MULTIPLY", sewn, 0.75)
    z = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[2]
    mud = n.ramp(m("SUBTRACT", m("ADD", 0.30, m("MULTIPLY", n.noise(15, 6, 0.7), 0.7)), m("MULTIPLY", z, 3.2)), (0.18, 0.0), (0.62, 0.80))
    base = n.mix(mud, base, n.mix(n.noise(50), (0.055, 0.040, 0.028), (0.125, 0.096, 0.068)))
    return n.set(Base_Color=base, Metallic=metal, Roughness=m("SUBTRACT", rough, m("MULTIPLY", metal, 0.45)), Normal=fine, Sheen_Weight=sheen, Sheen_Roughness=0.4, Sheen_Tint=(*[min(1, x * 6 + 0.1) for x in dye], 1))


def mindleech_part(kind, part):
    import look
    robe, mantle, thread, iris = LEECH[kind][5:]
    if part == "skin":
        return leech_skin(kind)
    if part == "robe":
        return fabric(kind, robe, "robe", 0.35, 0.55, tuple(x * 0.45 for x in thread))
    if part == "mantle":
        return fabric(kind, mantle, "mantle", 0.22, 0.20, thread, 0.82)
    if part == "panel":
        return fabric(kind, tuple(x * 1.3 for x in mantle), "panel", 0.22, 0.2, thread)
    if part == "web":                                                       # the collar's skin: thin, veined, light comes through
        n = N("web")
        vein = n.ramp(n.cells(42), (0.0, 1.0), (0.07, 0.0))
        base = n.mix(n.noise(22, 5), tuple(x * 0.5 for x in LEECH[kind][0]), tuple(x * 0.8 for x in LEECH[kind][3]))
        base = n.mix(n.math("MULTIPLY", vein, 0.7), base, (0.045, 0.010, 0.020))
        return n.set(Base_Color=base, Roughness=0.42, Normal=n.bump(vein, 0.0012, 0.6, n.bump(n.noise(130, 5), 0.001, 0.5)), Subsurface_Weight=0.5, Subsurface_Scale=0.01, Subsurface_Radius=(1.0, 0.3, 0.3), Transmission_Weight=0.0)
    if part == "leather":
        n = N("leather")
        t = scan(n, "brown_leather", 0.25)
        base = n.mix(1.0, t["diff"], (0.45, 0.32, 0.30), "MULTIPLY")
        return n.set(Base_Color=n.mix(n.ramp(n.noise(25, 5, 0.7), (0.5, 0.0), (0.68, 0.6)), base, (0.13, 0.075, 0.045)), Roughness=0.48, Normal=n.bump(t["disp"], 0.0012, 0.8))
    if part == "gold":
        n = N("gold")
        old = n.ramp(n.noise(70, 6, 0.72), (0.38, 0.0), (0.58, 1.0))
        return n.set(Base_Color=n.mix(old, (0.075, 0.046, 0.020), (0.72, 0.49, 0.20)), Metallic=1.0, Roughness=n.math("SUBTRACT", 0.50, n.math("MULTIPLY", old, 0.26)), Normal=n.bump(n.noise(230, 5, 0.7), 0.0005, 0.6))
    if part == "gem":
        n = N("gem")
        return n.set(Base_Color=n.mix(n.noise(140, 5, 0.7), (0.004, 0.010, 0.022), (0.030, 0.075, 0.110)), Roughness=0.05, Coat_Weight=1.0, Coat_Roughness=0.01, Subsurface_Weight=0.15, Subsurface_Scale=0.01)
    if part == "eye":
        return look.eye(iris)
    return look.hard(part)


# ---------------------------------------------------------------- for body.py: who is made of which of these
WHO = {"Widow": ("spider", "widow"), "Huntsman": ("spider", "huntsman"), "Pale": ("spider", "pale"), "MimicChest": ("mimic", "chest"), "MimicCrate": ("mimic", "crate"),
       "SlimeCube": ("slime", "cube"), "SlimeOoze": ("slime", "ooze"), "SlimeTar": ("slime", "tar"),
       "Mindleech": ("mindleech", "thinker"), "MindElder": ("mindleech", "elder"), "MindHusk": ("mindleech", "husk")}
SPIDER = {"skin": shell, "bristle": bristle, "bead": bead, "fang_long": fang_black, "claw": fang_black}


def part(who, kind, coat=""):
    what, sort = WHO[who]
    if what == "spider":
        return SPIDER.get(kind, lambda k: look.hard("fang"))(coat or sort)
    if what == "slime" and kind == "skin":
        return tar_sheet() if sort == "tar" else jelly_sheet(coat or sort)
    return globals()[f"{what}_part"](coat or sort, kind)
