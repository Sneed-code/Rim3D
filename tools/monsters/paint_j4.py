"""J4 materials. Scale is in metres unless local board coordinates are active."""

import os

L = os.getenv("LOOK", "")
SKIN, HARD, EYE = {}, {}, {}


def surface(k):
    from stuff import S

    n = S(k)
    n.mul = lambda x, y: n.math("MULTIPLY", x, y)
    n.add = lambda x, y: n.math("ADD", x, y)
    n.band = lambda x, a, b: n.ramp(x, (a, 0), (b, 1))
    return n


def small(k, a, b, scale=95, rough=0.76, metal=0, power=0):
    def build():
        n = surface(k)
        grain = n.noise(scale, 4, 0.69)
        c = n.mix(n.band(n.add(grain, n.mul(n.attr("M_make"), 0.16)), 0.32, 0.79), a, b)
        return n.set(
            Base_Color=c,
            Roughness=n.mul(rough, n.add(0.72, n.mul(grain, 0.48))),
            Metallic=metal,
            Normal=n.bump(grain, 0.002 if rough > 0.4 else 0.00017, 0.72),
            Emission_Color=c,
            Emission_Strength=n.mul(power, 1),
        )

    return build


HARD.update(
    pitch=small("pitch", (0.002, 0.001, 0.001), (0.016, 0.007, 0.004), 45, 0.24),
    glint=small("glint", (0.8, 0.42, 0.18), (1, 0.91, 0.64), 100, 0.13, 0, 2.8),
    frond=small("frond", (0.014, 0.043, 0.004), (0.22, 0.34, 0.045), 55),
    moss=small("moss", (0.014, 0.019, 0.005), (0.125, 0.150, 0.035), 205),
    earth=small("earth", (0.014, 0.007, 0.004), (0.13, 0.06, 0.018)),
    straw=small("straw", (0.07, 0.04, 0.01), (0.52, 0.35, 0.13)),
    floss=small("floss", (0.31, 0.27, 0.19), (0.9, 0.87, 0.75), 220),
    lichen=small(
        "lichen",
        (0.23, 0.04, 0.003) if L == "basalt" else (0.1, 0.104, 0.042),
        (0.94, 0.36, 0.01) if L == "basalt" else (0.54, 0.55, 0.33),
        144,
    ),
    resin=small("resin", (0.045, 0.004, 0.001), (0.96, 0.32, 0.022), 28, 0.14, 0, 0.73),
)
EYE.update(
    Tor=small("eye", (0.03, 0.016, 0.003), (0.91, 0.51, 0.12), 48, 0.15, 0.45, 0.108),
    Hogshead=small("eye", (0.006, 0.0003, 0.001), (0.31, 0.016, 0.026), 55, 0.09, 0, 0.34),
)


def rock():
    n = surface("rock")
    here = n.at
    n.each()
    first, second, tint = {
        "basalt": ("dark_rock", "seaside_rock", (0.67, 0.79, 0.97)),
        "sandstone": ("sandstone_cracks", "rock_face_03", (0.92, 0.66, 0.50)),
    }.get(L, ("rock_surface", "mossy_rock", (1, 0.98, 0.91)))
    mask = n.band(n.noise(3.2), 0.44, 0.62)
    base = n.mix(mask, n.tex(first, "Diffuse", 1.12), n.tex(second, "Diffuse", 1.39))
    base = n.times(
        n.times(base, tint), n.ramp(n.attr("M_make"), (0, (0.48, 0.58, 0.69)), (0.51, (1, 1, 1)), (1, (1.64, 1.39, 1.1)))
    )
    h = n.mix(mask, n.tex(first, "Disp", 1.12), n.tex(second, "Disp", 1.39))
    grain = n.noise(187, 3, 0.7)
    strata = n.noise(47, 3, 0.61, (0.056, 0.08, 1))
    if L == "sandstone":
        base = n.times(base, n.add(0.38, n.mul(strata, 1.14)))
    else:
        vein = n.ramp(
            n.add(n.noise(3.6, 3, 0.47, (0.45, 0.6, 1.8)), n.mul(grain, 0.055)), (0.505, 0), (0.511, 0.68), (0.518, 0)
        )
        base = n.mix(n.mul(vein, 0.30 if L == "basalt" else 0.55), base, (0.68, 0.59, 0.465))
    base = n.times(base, n.ramp(grain, (0.25, 0.39), (0.59, 1.08), (0.73, 2.08)))
    seam = n.ramp(strata, (0.24, 0.88), (0.34, 0))
    base = n.mix(seam, base, (0.035, 0.021, 0.012))
    rub = n.mul(n.attr("M_edge"), n.band(n.noise(9), 0.42, 0.67))
    base = n.mix(n.mul(rub, 0.46), base, (0.41, 0.335, 0.24))
    n.at = here
    base, _ = n.mud(base, 0.32)
    normal = n.bump(h, 0.037, 0.89)
    normal = n.bump(strata, 0.004, 0.72, normal)
    normal = n.bump(grain, 0.003, 0.73, normal)
    return n.set(Base_Color=base, Roughness=n.math("SUBTRACT", 0.81, n.mul(0.45, rub)), Normal=normal)


HARD["rock"] = rock


def carbon(n, base, amount, deep):
    split = n.band(n.add(n.cells(32), n.mul(n.noise(96), 0.068)), 0.038, 0.09)
    ash = n.band(n.add(n.noise(7), n.mul(n.up(), 0.14)), 0.55, 0.76)
    coal = n.mix(ash, (0.018, 0.015, 0.015), (0.25, 0.238, 0.208))
    coal = n.mix(split, (0.003, 0.001, 0.0005), coal)
    ember = n.mul(n.mul(amount, deep), n.mul(n.math("SUBTRACT", 1, split), n.band(n.noise(12), 0.535, 0.68)))
    return n.mix(amount, base, coal), n.mul(amount, split), ember


def bark(k="skin"):
    n = surface(k)
    mask = n.band(n.noise(2.3), 0.37, 0.57)

    def scan(part):
        return n.mix(mask, n.tex("tree_bark_03", part, 1.32), n.tex("jolcham_oak_bark_01", part, 1.04))

    base = n.tone(scan("Diffuse"), sat=0.87, val=1.16)
    fine = n.bump(scan("Disp"), 0.036, 0.86)
    deep = n.attr("M_deepbark")
    hollow = n.attr("M_hollow")
    flake = n.noise(54, 4, 0.7, (1, 1, 0.19))
    fine = n.bump(flake, 0.006, 0.64, fine)
    if L == "blossom":
        bands = n.noise(93, 3, 0.57, (0.044, 0.044, 1))
        base = n.times(base, (1.38, 0.86, 0.83))
        base = n.mix(n.band(bands, 0.627, 0.71), base, (0.44, 0.29, 0.195))
        fine = n.bump(bands, 0.004, 0.68, fine)
    base = n.mix(n.mul(deep, 0.76), base, (0.018, 0.01, 0.004))
    moss = n.band(n.add(n.noise(3.7), n.mul(0.23, n.up())), 0.602, 0.735)
    base = n.mix(moss, base, n.mix(n.noise(115), (0.009, 0.022, 0.004), (0.148, 0.202, 0.038)))
    fine = n.bump(n.mul(moss, n.noise(155)), 0.009, 0.83, fine)
    base = n.mix(n.mul(n.attr("M_torn"), flake), base, (0.41, 0.255, 0.13))
    base = n.mix(n.band(hollow, 0.15, 0.72), base, (0.012, 0.005, 0.002))
    heat = 0
    if L == "burnt":
        x = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs[0]
        amount = n.band(n.add(n.add(0.14, n.noise(1.7)), n.mul(x, 0.41)), 0.38, 0.65)
        base, h, heat = carbon(n, base, amount, n.add(hollow, n.mul(deep, 0.24)))
        fine = n.bump(h, 0.005, 0.76, fine)
    return n.set(
        Base_Color=base,
        Normal=fine,
        Roughness=n.add(0.61, n.mul(0.32, flake)),
        Emission_Color=(1, 0.058, 0.001, 1),
        Emission_Strength=n.mul(heat, 2.4),
    )


def leaves():
    n = surface("leaf")
    x = n.math("ABSOLUTE", n.attr("M_px"))
    y = n.attr("M_py")
    age = n.attr("M_make")
    c = n.ramp(age, (0, (0.017, 0.048, 0.008)), (0.7, (0.105, 0.207, 0.03)), (1, (0.38, 0.176, 0.024)))
    rib = n.ramp(x, (0.01, 1), (0.07, 0))
    side = n.math("FRACT", n.math("SUBTRACT", n.mul(y, 7), n.mul(x, 1.85)))
    veins = n.math("MAXIMUM", rib, n.ramp(side, (0.04, 0.43), (0.13, 0)))
    c = n.mix(veins, n.times(c, n.add(0.36, n.noise(47))), (0.34, 0.38, 0.091))
    return n.set(Base_Color=c, Roughness=0.52, Normal=n.bump(veins, 0.00085, 0.65))


SKIN["OldGrowth"] = bark
HARD.update(
    rind=lambda: bark("rind"),
    leaf=leaves,
    heartwood=small("heartwood", (0.042, 0.021, 0.009), (0.459, 0.291, 0.124) if L != "burnt" else (0.083, 0.054, 0.036)),
    petal=small("petal", (0.83, 0.31, 0.397), (1, 1, 0.98), 38, 0.55),
    pollen=small("pollen", (0.45, 0.13, 0.034), (1, 0.66, 0.24)),
    ember=small("ember", (0.14, 0.007, 0.001), (1, 0.12, 0.004), 105, 0.64, 0, 2.4),
    beard=small("beard", (0.03, 0.021, 0.01), (0.17, 0.192, 0.06)),
)


def wood(k):
    n = surface(k)
    world = n.at
    x, y, make = n.attr("M_px"), n.attr("M_py"), n.attr("M_make")
    across, along = (x, y) if k == "stave" else (n.math("PINGPONG", n.mul(y, 4), 1), x)
    u = n.add(n.math("FLOOR", n.mul(make, 8.99)), n.add(0.12, n.mul(0.76, across)))
    v = n.add(n.mul(along, 0.78), n.mul(make, 8.77))
    n.at = n.new("ShaderNodeCombineXYZ", X=n.mul(u, 1 / 9), Y=v, Z=make).outputs[0]

    def board(part):
        return n.mix(
            n.mul(0.39, n.band(n.noise(4), 0.42, 0.58)),
            n.tex("weathered_planks", part, 1, n.at),
            n.tex("medieval_wood", part, 1.32, n.at),
        )

    fibre = n.noise(135, 4, 0.59, (1, 0.057, 0.1))
    ray = n.band(n.noise(214, 2, 0.51, (0.12, 1, 0.1)), 0.681, 0.748)
    pore = n.ramp(n.cells(47, "F1"), (0.038, 1), (0.114, 0))
    base = n.tone(board("Diffuse"), sat=1.23, val=2.54)
    base = n.times(base, n.add(0.58, n.mul(0.89, make)))
    base = n.mix(n.mul(ray, 0.56), base, (0.64, 0.4, 0.163))
    base = n.times(base, n.ramp(fibre, (0.23, 0.24), (0.49, 0.97), (0.75, 1.52)))
    base = n.mix(pore, base, (0.009, 0.004, 0.001))
    fine = n.bump(board("Disp"), 0.012, 0.88)
    fine = n.bump(n.math("SUBTRACT", fibre, pore), 0.0026, 0.71, fine)
    n.at = world
    seam = n.ramp(across, (0, 1), (0.14, 0), (0.87, 0), (1, 1))
    leak = n.band(n.add(n.mul(seam, 0.38), n.noise(10, 4, 0.71, (1, 1, 0.17))), 0.64, 0.93)
    if k == "stave":
        base = n.mix(leak, base, (0.062, 0.009, 0.015))
    edge = n.attr("M_edge")
    base = n.mix(n.mul(0.43, edge), base, (0.42, 0.269, 0.127))
    heat = 0
    rough = n.add(0.48, n.mul(fibre, 0.46))
    if L == "charred":
        burnt = n.band(n.add(n.noise(3), n.mul(seam, 0.25)), 0.27, 0.49)
        base, h, heat = carbon(n, base, burnt, seam)
        fine = n.bump(h, 0.004, 0.81, fine)
    elif L == "hulk":
        tar = n.band(n.add(n.noise(5), n.mul(seam, 0.23)), 0.31, 0.58)
        base = n.mix(tar, base, n.times(base, (0.125, 0.174, 0.204)))
        rough = n.math("SUBTRACT", rough, n.mul(tar, 0.32))
    else:
        mould = n.band(n.math("SUBTRACT", n.noise(6), n.mul(n.up(), 0.28)), 0.645, 0.777)
        base = n.mix(mould, base, n.mix(n.noise(91), (0.022, 0.035, 0.009), (0.17, 0.178, 0.087)))
        fine = n.bump(n.mul(mould, n.noise(113)), 0.004, 0.8, fine)
    base, _ = n.mud(base, 0.25)
    return n.set(
        Base_Color=base, Normal=fine, Roughness=rough, Emission_Color=(1, 0.083, 0.003, 1), Emission_Strength=n.mul(2.7, heat)
    )


def hoop():
    n = surface("hoop")
    n.each()
    scan = n.tex("rusty_metal_04", "Diffuse", 0.79)
    rust = n.band(n.add(n.noise(9, 4, 0.7, (1, 1, 0.36)), n.mul(0.22, n.noise(51))), 0.56, 0.73)
    iron = n.mix(n.noise(42), (0.013, 0.014, 0.016), (0.107, 0.105, 0.103))
    base = n.mix(rust, iron, n.tone(scan, sat=1.38))
    rub = n.mul(n.attr("M_edge"), n.band(n.noise(58), 0.36, 0.63))
    base = n.mix(rub, base, (0.37, 0.335, 0.29))
    return n.set(
        Base_Color=base,
        Metallic=n.math("SUBTRACT", 0.96, n.mul(rust, 0.76)),
        Roughness=n.add(0.33, n.mul(rust, 0.39)),
        Normal=n.bump(n.noise(132), 0.0016, 0.65, n.bump(n.tex("rusty_metal_04", "Disp", 0.79), 0.006, 0.84)),
    )


HARD.update(
    stave=lambda: wood("stave"),
    timber=lambda: wood("timber"),
    hoop=hoop,
    brand=small("brand", (0.005, 0.002, 0.001), (0.055, 0.016, 0.002)),
    oakum=small("oakum", (0.011, 0.01, 0.009), (0.15, 0.1, 0.06), 184),
    weed=small("weed", (0.017, 0.02, 0.002), (0.18, 0.211, 0.033)),
    shell=small("shell", (0.205, 0.123, 0.09), (0.78, 0.738, 0.592)),
    peg=small("peg", (0.064, 0.024, 0.007), (0.48, 0.28, 0.103) if L == "cask" or not L else (0.119, 0.07, 0.043), 162),
    stud=small("stud", (0.046, 0.028, 0.023), (0.74, 0.287, 0.12) if L == "hulk" else (0.31, 0.266, 0.214), 87, 0.39, 0.83),
    rope=small("rope", (0.052, 0.035, 0.021), (0.434, 0.316, 0.178) if L != "charred" else (0.11, 0.083, 0.056), 196, 0.92),
)
