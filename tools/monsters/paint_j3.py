"""Fused sand and foundry finishes. All scan distances in metres."""

import os
from functools import partial


def mineral(kind):
    from stuff import S

    n = S(kind)
    look = os.getenv("LOOK")
    sand, glass, light = {
        "volcanic": ((0.032, 0.033, 0.039), (0.009, 0.115, 0.054), (0.15, 0.96, 0.72)),
        "rust": ((0.328, 0.086, 0.04), (0.26, 0.068, 0.009), (1, 0.45, 0.1)),
    }.get(look, ((0.305, 0.252, 0.189), (0.032, 0.065, 0.083), (0.35, 0.71, 1)))
    grain = n.noise(415, 2, 0.64)
    bubbles = n.ramp(n.cells(215, "F1"), (0.12, 1), (0.26, 0))
    if kind == "vitreous":
        depth = n.attr("M_depth")
        col = n.mix(n.noise(48), (0.003, 0.006, 0.009), glass)
        return n.set(
            Base_Color=n.mix(bubbles, col, glass),
            Roughness=n.ramp(grain, (0.32, 0.09), (0.68, 0.29)),
            Normal=n.bump(bubbles, 0.00052, 0.74, n.bump(n.noise(73, 2), 0.0014, 0.8)),
            Emission_Color=(*light, 1),
            Emission_Strength=n.math("MULTIPLY", depth, n.ramp(n.noise(34, 4, 0.7), (0.40, 0.35), (0.66, 1.2), (0.8, 2.6))),
        )
    n.each()
    col = {
        "grit": tuple(v * 0.65 for v in sand),
        "shellchip": (0.84, 0.61, 0.45),
        "brick": (0.36, 0.126, 0.05),
        "silt": (0.078, 0.042, 0.018),
        "cinder": (0.15, 0.145, 0.137),
    }.get(kind, sand)
    a = n.tex("rock_surface", "Diffuse", 1.42)
    b = n.tex("old_sandstone_02", "Diffuse", 1.64)
    mask = n.ramp(n.noise(9), (0.39, 0), (0.57, 1))
    base = n.times(col, n.tone(n.mix(mask, a, b), sat=0.28, val=6.6))
    base = n.times(base, n.ramp(grain, (0.29, 0.55), (0.55, 1.0), (0.71, 1.45)))
    fused = kind in ("crust", "grit") and os.getenv("LOOK") in (None, "dune", "volcanic", "rust")
    melt = n.ramp(n.noise(11, 6, 0.70), (0.42, 0), (0.50, 1)) if fused else n.ramp(n.noise(24, 4, 0.69), (0.516, 0), (0.623, 0.97))
    if fused:                                             # what the bolt melted is smoky glass, streaked and full of gas; the sand only clings to it
        streak = n.noise(17, 6, 0.72, (1, 1, 0.16))
        smoke = n.mix(n.ramp(streak, (0.36, 0), (0.60, 1)), tuple(0.10 * g + 0.004 for g in glass), tuple(1.5 * g + 0.012 for g in glass))
        smoke = n.mix(n.ramp(streak, (0.62, 0), (0.72, 0.55)), smoke, tuple(0.35 * v + 0.10 for v in sand))
        smoke = n.mix(n.math("MULTIPLY", bubbles, 0.35), smoke, (0.30, 0.31, 0.29))
        base = n.mix(melt, base, smoke)
        live = n.math("MULTIPLY", n.ramp(n.cells(9), (0, 1), (0.022, 0)), n.ramp(n.noise(5, 3), (0.47, 0), (0.60, 1)))
    normal = n.bump(n.tex("rock_surface", "Disp", 1.42), 0.009, 0.8)
    normal = n.bump(grain, 0.0025, 0.84, normal)
    if fused:
        normal = n.bump(streak, 0.004, 0.7, normal)
        return n.set(Base_Color=base, Roughness=n.ramp(melt, (0, 0.88), (1, 0.11)), Normal=normal, Emission_Color=(*light, 1), Emission_Strength=n.math("MULTIPLY", live, 1.6))
    return n.set(Base_Color=base, Roughness=n.ramp(melt, (0, 0.84), (1, 0.34)), Normal=normal)


def metal(kind):
    from stuff import S

    n = S(kind)
    look = os.getenv("LOOK", "furnace")
    wreck = look == "wreck"
    copper = look == "still" and kind == "iron"
    alloy = kind == "alloy"
    mul = lambda a, b: n.math("MULTIPLY", a, b)
    add = lambda a, b: n.math("ADD", a, b)
    base = {
        "steel": (0.37, 0.358, 0.341),
        "alloy": (0.74, 0.412, 0.124),
        "grease": (0.017, 0.012, 0.009),
        "relic": (0.28, 0.086, 0.021),
    }.get(kind, (0.64, 0.233, 0.092) if copper else (0.085, 0.084, 0.085))
    seam = n.nook(0.044)
    for node in n.t.nodes:
        if node.type == "AMBIENT_OCCLUSION":
            node.samples = 2
    streak = n.noise(38, 4, 0.62, (1, 1, 0.14))
    pit = n.noise(112, 4, 0.7)
    grain = n.noise(322, 2)
    n.each(0.4)
    area = n.noise(6, 4, 0.64)
    a = n.tex("rusty_metal_04", "Diffuse", 1.8)
    b = n.tex("rusty_metal_02", "Diffuse", 1.65)
    patina = n.mix(n.ramp(area, (0.41, 0), (0.6, 0.86)), a, b)
    clean = n.times(base, n.ramp(n.grey(patina), (0.01, 0.49), (0.17, 1.24), (0.56, 1.57)))
    if kind == "firebar" and not wreck:
        clean = n.mix(
            0.68,
            clean,
            n.ramp(area, (0.32, (0.04, 0.073, 0.145)), (0.51, (0.15, 0.076, 0.091)), (0.64, (0.39, 0.225, 0.064))),
        )
    deposit = add(add(mul(area, 0.5), mul(streak, 0.27)), add(mul(seam, 0.51), mul(pit, 0.23)))
    tarnish = n.ramp(
        deposit, (0.31 if wreck else 0.50 if copper else 0.537, 0), (0.49 if wreck else 0.621 if copper else 0.715, 0.98)
    )
    rust = n.times(n.tone(patina, sat=1.31, val=1.38), (0.86, 0.48, 0.33))
    if (copper or alloy) and not wreck:
        rust = n.ramp(pit, (0.29, (0.012, 0.04, 0.029)), (0.51, (0.028, 0.201, 0.153)), (0.71, (0.125, 0.333, 0.252)))
    if wreck:
        rust = n.mix(
            0.44,
            rust,
            n.ramp(pit, (0.32, (0.036, 0.009, 0.004)), (0.57, (0.221, 0.059, 0.021)), (0.72, (0.546, 0.209, 0.051))),
        )
        moss = n.ramp(add(add(mul(n.up(), 0.18), mul(area, 0.76)), mul(grain, 0.28)), (0.622, 0), (0.746, 1))
        rust = n.mix(moss, rust, n.ramp(pit, (0.34, (0.017, 0.029, 0.006)), (0.66, (0.127, 0.162, 0.037))))
    color = n.mix(tarnish, clean, rust)
    rub = mul(n.attr("M_edge"), n.ramp(pit, (0.41, 0), (0.62, 0.18 if wreck else 0.67)))
    color = n.mix(rub, color, (0.58, 0.494, 0.362) if copper else (0.432, 0.43, 0.412))
    color = n.times(color, n.ramp(seam, (0, 1), (0.74, 0.28)))
    rough = add(mul(tarnish, 0.39), n.ramp(grain, (0.29, 0.245), (0.71, 0.47)))
    hammered = n.bump(n.noise(32, 2), 0.0048 if copper else 0.0021, 0.69)
    height = n.tex("rusty_metal_04", "Disp", 1.8)
    normal = n.bump(height, 0.018 if wreck else 0.008, 0.81, hammered)
    normal = n.bump(mul(pit, tarnish), 0.005 if wreck else 0.002, 0.8, normal)
    normal = n.bump(grain, 0.00062, 0.58, normal)
    return n.set(Base_Color=color, Roughness=rough, Metallic=n.math("SUBTRACT", 0.91, mul(0.87, tarnish)), Normal=normal)


def coals():
    from stuff import S, fire_colour

    if os.getenv("LOOK") == "wreck":
        return mineral("cinder")
    n = S("coal")
    ash = n.noise(42, 5, 0.71)
    heat = n.math("ADD", n.math("MULTIPLY", n.attr("M_heat"), 0.78), n.math("SUBTRACT", 0.53, ash))
    return n.set(
        Base_Color=n.ramp(ash, (0.44, (0.007, 0.004, 0.003)), (0.61, (0.212, 0.18, 0.138))),
        Roughness=0.91,
        Emission_Color=fire_colour(n, heat),
        Emission_Strength=n.math("ADD", 5.1, 0),
        Normal=n.bump(ash, 0.008, 0.75),
    )


SKIN, EYE = {}, {}
HARD = {k: partial(mineral, k) for k in "crust grit vitreous shellchip brick silt cinder".split()}
HARD.update({k: partial(metal, k) for k in "alloy relic steel grease iron firebar".split()})

HARD["coal"] = coals
