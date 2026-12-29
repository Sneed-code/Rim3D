"""Opaque, bakeable surface layers. All coordinates in metres."""

import os


def palette(name):
    from stuff import S

    n = S(name)
    n.mul = lambda a, b: n.math("MULTIPLY", a, b)
    n.add = lambda a, b: n.math("ADD", a, b)
    n.sub = lambda a, b: n.math("SUBTRACT", a, b)
    n.mask = lambda a, l, h: n.ramp(a, (l, 0.0), (h, 1.0))
    n.inv = lambda a: n.sub(1.0, a)
    n.xyz = n.new("ShaderNodeSeparateXYZ", Vector=n.at).outputs
    return n


def clay():
    n = palette("skin")
    look = os.getenv("LOOK", "river")
    dry, wet, split, press, deep = [n.attr("M_" + m) for m in ("dry", "wet", "split", "press", "deep")]
    earth = n.tex("clay_floor_001", "Diffuse", 0.91)
    plates = n.tex("mud_cracked_dry_03", "Diffuse", 1.28)
    grain = n.tex("clay_floor_001", "Disp", 0.91)
    lip = n.tex("mud_cracked_dry_03", "Disp", 1.28)
    cloud = n.noise(3.2, 6, 0.64)
    grit = n.noise(105, 3, 0.67)
    scratch = n.noise(104, 3, 0.54, (1, 0.8, 0.13))
    tone = n.mix(dry, n.tone(earth, sat=0.22, val=1.12), n.tone(plates, sat=0.38, val=0.71))
    tone = n.times(tone, n.mix(cloud, (0.52, 0.48, 0.46), (1.36, 1.26, 1.12)))
    fissure = n.mul(dry, split)
    rough = n.sub(n.add(0.62, n.mul(dry, 0.23)), n.mul(wet, 0.39))
    metal = 0.0
    if look == "river":
        damp = n.mask(wet, 0.11, 0.65)
        tone = n.times(tone, n.sub(1.0, n.mul(damp, 0.46)))
        tone = n.mix(n.mul(n.mask(grit, 0.66, 0.705), 0.47), tone, (0.362, 0.28, 0.17))
    if look == "terracotta":
        tone = n.times(n.tone(tone, sat=0.23, val=1.65), (1.43, 0.355, 0.143))
        ash = n.mask(n.add(n.mul(n.xyz[0], 0.36), cloud), 0.63, 0.82)
        tone = n.mix(ash, tone, n.mix(grit, (0.012, 0.008, 0.007), (0.069, 0.041, 0.033)))
        chip = n.mask(n.attr("M_core"), 0.36, 0.52)
        tone = n.mix(chip, tone, n.mix(grit, (0.335, 0.12, 0.04), (0.83, 0.55, 0.294)))
        rough = n.add(0.49, n.mul(grit, 0.36))
    if look == "kaolin":
        tone = n.mix(0.61, n.tone(tone, sat=0.12, val=2.1), (0.79, 0.76, 0.68))
        stain = n.add(n.high(), n.mul(n.noise(8, 4, 0.53, (1, 1, 0.085)), 0.71))
        # ramp sockets clamp their input, rescale the elevation first
        glaze = n.mask(n.mul(stain, 0.34), 0.747, 0.768)
        enamel = n.ramp(
            cloud, (0.27, (0.006, 0.035, 0.051)), (0.51, (0.018, 0.183, 0.205)), (0.75, (0.24, 0.58, 0.47))
        )
        tone = n.mix(glaze, tone, enamel)
        rough = n.sub(0.62, n.mul(glaze, 0.45))
        metal = n.mask(fissure, 0.29, 0.55)
    if look != "river":
        craze = n.mul(n.inv(n.mask(n.cells(32), 0.001, 0.026)), n.mask(cloud, 0.34, 0.59))
        tone = n.times(tone, n.sub(1.0, n.mul(craze, 0.65)))
        rough = n.add(rough, n.mul(craze, 0.14))
    tone = n.times(tone, n.sub(1.0, n.mul(fissure, 0.79)))
    tone = n.mix(n.mask(deep, 0.27, 0.78), tone, (0.009, 0.005, 0.003))
    if look == "kaolin":
        tone = n.mix(metal, tone, n.mix(grit, (0.44, 0.175, 0.025), (1.0, 0.74, 0.23)))
        rough = n.sub(rough, n.mul(metal, 0.22))
    tone, _ = n.mud(tone, 0.20)
    fine = n.bump(n.mul(lip, dry), 0.017, 0.8)
    fine = n.bump(grain, 0.066, 0.9, fine)
    fine = n.bump(n.mul(scratch, n.add(0.19, press)), 0.002, 0.73, fine)
    fine = n.bump(grit, 0.0023, 0.76, fine)
    fine = n.bump(n.sub(metal, fissure), 0.003, 0.77, fine)
    return n.set(Base_Color=tone, Roughness=rough, Normal=fine, Metallic=metal)


def debris(kind):
    n = palette(kind)
    a, b = {
        "reed": ((0.081, 0.033, 0.009), (0.71, 0.47, 0.164)),
        "shell": ((0.13, 0.077, 0.054), (0.92, 0.8, 0.62)),
        "lead": ((0.033, 0.03, 0.042), (0.291, 0.309, 0.327)),
        "sherd": ((0.133, 0.027, 0.014), (0.68, 0.245, 0.093)),
        "grit": ((0.02, 0.015, 0.013), (0.27, 0.23, 0.19)),
    }[kind]
    pit = n.noise(188, 4)
    key = n.noise(27, 5)
    tone = n.mix(n.mask(key, 0.28, 0.69), a, b)
    if kind == "lead":
        x, y = n.attr("M_px"), n.attr("M_py")
        # Incised fork and chevrons on the bent foil
        line = lambda q: n.inv(n.mask(n.math("ABSOLUTE", q), 0.005, 0.027))
        f = n.math("FRACT", n.mul(y, 5))
        stem = line(n.sub(x, n.add(0.46, n.mul(y, 0.094))))
        fork = line(n.sub(n.math("ABSOLUTE", n.sub(x, 0.52)), n.mul(f, n.add(0.31, n.mul(y, 0.24)))))
        cut = n.mul(n.mask(y, 0.27, 0.32), n.add(stem, n.mul(fork, n.inv(n.mask(f, 0.62, 0.76)))))
        tone = n.mix(cut, tone, (0.011, 0.009, 0.014))
        pit = n.sub(pit, cut)
    if kind == "sherd":
        tone = n.mix(n.mask(n.math("SINE", n.mul(n.attr("M_py"), 14)), 0.64, 0.73), tone, (0.039, 0.017, 0.012))
    return n.set(
        Base_Color=tone,
        Normal=n.bump(pit, 0.0018, 0.85),
        Roughness=n.add(0.29, n.mul(pit, 0.47)),
        Metallic=0.86 if kind == "lead" else 0.0,
    )


SKIN = {"Slip": clay}
HARD = {k: lambda k=k: debris(k) for k in ("lead", "reed", "shell", "sherd", "grit")}
EYE = {}


def ice():
    n = palette("ice")
    look = os.getenv("LOOK", "glacier")
    lake = look == "black"
    dirty = look == "moraine"
    white = (0.86, 0.943, 0.99)
    edge = n.attr("M_edge")
    hollow = n.attr("M_well")
    top = n.mask(n.add(n.mul(n.up(), 0.67), n.mul(n.noise(12, 6, 0.69), 0.56)), 0.55, 0.88)
    if lake:
        top = n.mul(top, 0.29)
    else:                                                 # weathered glacier ice is white and grainy; only where it broke lately does one see down into the blue
        old = n.mask(n.add(n.mul(n.noise(1.7, 6, 0.62), 0.8), n.mul(n.up(), 0.22)), 0.42, 0.60)
        top = n.math("MAXIMUM", top, n.mul(old, 0.80))
    dust = n.noise(4, 6, 0.65, (0.35, 0.53, 3.3))
    if dirty:
        dust = n.add(
            n.mul(dust, 0.51),
            n.add(n.mul(n.noise(4, 6, 0.72), 0.34), n.mul(n.noise(27, 5, 0.57, (1, 1, 0.19)), 0.15)),
        )
    band = n.mask(dust, 0.437 if dirty else 0.632, 0.531 if dirty else 0.704)
    pits = n.tex("dark_rock", "Disp", 0.84)
    silt = n.tex("clay_floor_001", "Diffuse", 0.78)
    dirtyrock = n.tex("dark_rock", "Diffuse", 0.84)
    trails = n.noise(26, 4, 0.57, (1, 1, 0.092))
    n.each()
    cloudy = n.mask(n.noise(3.7, 5, 0.61), 0.36, 0.67)
    depth = (0.004, 0.010, 0.014) if lake else (0.012, 0.066, 0.088)
    shallow = (0.030, 0.045, 0.054) if lake else (0.200, 0.375, 0.420)
    col = n.mix(cloudy, depth, shallow)
    strata = n.noise(12, 4, 0.63, (0.41, 0.52, 2.75))
    col = n.mix(n.mul(n.mask(strata, 0.48, 0.71), 0.12 if lake else 0.43), col, (0.62, 0.74, 0.77))
    local = n.at
    shift = n.new("ShaderNodeTexNoise", Vector=local, Scale=6.8, Detail=4.0, Roughness=0.6).outputs["Color"]
    warp = n.new("ShaderNodeVectorMath")
    warp.operation = "MULTIPLY_ADD"
    n.t.links.new(shift, warp.inputs[0])
    warp.inputs[1].default_value = (0.047, 0.061, 0.036)
    n.t.links.new(local, warp.inputs[2])
    n.at = warp.outputs[0]
    # Two scales of trapped fracture, one diffuse and one with bright hairline edges.
    for size, thickness, amount in [(2.6, 0.05, 0.30), (9.0, 0.016, 0.30)]:
        wall = n.cells(size)
        line = n.inv(n.mask(wall, 0.002, thickness))
        col = n.mix(n.mul(line, n.mul(n.mask(n.noise(size * 0.78, 3), 0.46, 0.65), amount)), col, white)
    n.at = n.new("ShaderNodeMapping", Vector=local, Scale=(1, 1, 3.8 if lake else 1.36)).outputs[0]
    train = n.noise(13, 3, 0.56, (1, 1, 0.11))
    bubbles = n.cells(18 if lake else 56, "F1")
    pocket = n.mul(n.mask(train, 0.5, 0.62), n.inv(n.mask(bubbles, 0.26 if lake else 0.134, 0.31 if lake else 0.219)))
    if lake:
        # Stacks of thin frozen gas pockets. Each vertical column has a common centre.
        n.at = n.new("ShaderNodeMapping", Vector=local, Scale=(1, 1, 0.012)).outputs[0]
        centre = n.cells(9, "F1")
        slices = n.math("SINE", n.add(n.mul(n.high(), 361.0), n.mul(centre, 11)))
        stack = n.mul(n.inv(n.mask(centre, 0.18, 0.31)), n.mask(slices, 0.42, 0.86))
        pocket = n.math("MAXIMUM", n.mul(pocket, 0.5), stack)
    n.at = local
    col = n.mix(pocket, col, white)
    col = n.mix(n.mul(edge, 0.45), col, (0.66, 0.80, 0.84))
    col = n.mix(band, col, n.mix(n.mask(pits, 0.49, 0.83), dirtyrock, n.times(n.tone(silt, sat=0.55, val=0.8), (0.90, 0.80, 0.70))))
    hoar = n.noise(112, 4, 0.64)
    honey = n.cells(33, "F1")
    crust = n.mul(top, n.mask(honey, 0.09, 0.31))
    col = n.mix(crust, col, n.mix(hoar, (0.55, 0.68, 0.75), white))
    col = n.mix(n.mask(hollow, 0.03, 0.61), col, n.mix(hollow, (0.001, 0.003, 0.016), (0.002, 0.032, 0.128)))
    water = n.mask(trails, 0.6, 0.71)
    rough = n.add(0.104, n.add(n.mul(crust, 0.58), n.mul(band, 0.32)))
    rough = n.add(rough, n.mul(0.091, n.inv(water)))
    frost = n.noise(68, 5, 0.69)
    col = n.mix(n.mul(n.mask(frost, 0.52, 0.68), n.add(0.105, n.mul(top, 0.73))), col, white)
    fine = n.bump(pits, 0.014, 0.73)
    fine = n.bump(n.noise(18, 3, 0.6, (1, 1, 0.42)), 0.006, 0.66, fine)
    fine = n.bump(frost, 0.0019, 0.8, fine)
    fine = n.bump(water, 0.002, 0.65, fine)
    fine = n.bump(crust, 0.009, 0.75, fine)
    fine = n.bump(n.mul(hoar, n.add(0.125, crust)), 0.004, 0.78, fine)
    return n.set(Base_Color=col, Roughness=rough, Normal=fine)


def eye():
    n = palette("eye")
    ice = n.noise(124, 4)
    col = n.mix(ice, (0.001, 0.009, 0.062), (0.028, 0.63, 1.0))
    return n.set(
        Base_Color=col,
        Emission_Color=col,
        Emission_Strength=n.add(0.5, n.mul(n.mask(ice, 0.39, 0.63), 4.5)),
        Normal=n.bump(ice, 0.003, 0.9),
        Roughness=0.23,
    )


HARD["ice"] = ice
EYE["Calving"] = eye
