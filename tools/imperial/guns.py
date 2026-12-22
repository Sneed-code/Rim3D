"""The ship's guns. Each is a dict of parts: name -> (Kit, pivot, parent). At rest every gun points to -y (the bow).
"Yaw" turns about z at its pivot, "Pitch" about x (up is positive elevation), "Barrel<n>" slides back along +y in recoil.
"""
import math

from islib import R, T, Kit, basis
from mathutils import Vector


def barrel(k, L, r, sleeve=.38, brake=True, seg=16, gold=True):
    """A gun tube from the origin along -y: breech sleeve with bands, tapered tube, muzzle brake, dark bore."""
    B = basis((0, 0, 0), (0, -1, 0))
    S, G, D = "IS_Steel", "IS_Gold" if gold else "IS_Steel", "IS_Dark"
    a = L * sleeve
    prof = [(r * 1.3, 0), (r * 1.55, .06), (r * 1.55, a * .42), (r * 1.38, a * .46), (r * 1.38, a * .54), (r * 1.62, a * .57), (r * 1.62, a * .68), (r * 1.36, a * .72),
            (r * 1.36, a * .92), (r * 1.18, a), (r, a + .1), (r * .84, L * .86)]
    mats = [S, S, S, S, G, G, G, S, S, S, D]
    if brake:
        prof += [(r * .84, L * .861), (r * 1.2, L * .875), (r * 1.2, L * .925), (r * 1.0, L * .932), (r * 1.0, L * .948), (r * 1.2, L * .955), (r * 1.2, L - .02), (r * 1.08, L)]
        mats += [S] * 7 + [S]
    else:
        prof += [(r * .92, L * .865), (r * .92, L)]
        mats += [S, S]
    prof += [(r * .62, L), (r * .56, L * .93), (.01, L * .93)]
    mats += [S, D, D]
    k.lathe(prof, S, seg, B, .45, False, mats=mats[:len(prof) - 1])


def flatring(k, r, h, z=0.0, seg=36):
    """Turret ring: stepped steel race with bolts."""
    k.lathe([(r * 1.16, z), (r * 1.16, z + h * .35), (r * 1.1, z + h * .45), (r * 1.02, z + h * .45), (r * 1.0, z + h * .7), (r * .92, z + h * .72), (r * .92, z + h)], "IS_Steel", seg, None, .45)
    for i in range(seg // 2):
        a = math.tau * i / (seg // 2)
        with k.at(T(math.cos(a) * r * 1.06, math.sin(a) * r * 1.06, z + h * .45)):
            k.bolt(.07)


def heavy(name="IS_TurretHeavy", s=1.0, rich=True):
    """Twin main gun. Body about 8 x 8.5 x 4.3 m, barrels 11.5 m."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    flatring(b, 4.3, 1.0)
    # body: a faceted wedge, wide at the back
    W = [(-2.9, -4.1, 0.1), (2.9, -4.1, 0.1), (3.9, -2.4, 0.1), (3.9, 3.8, 0.1), (3.0, 4.8, 0.1), (-3.0, 4.8, 0.1), (-3.9, 3.8, 0.1), (-3.9, -2.4, 0.1),
         (-3.1, -4.5, 1.2), (3.1, -4.5, 1.2), (4.35, -2.5, 1.2), (4.35, 4.0, 1.2), (3.2, 5.2, 1.2), (-3.2, 5.2, 1.2), (-4.35, 4.0, 1.2), (-4.35, -2.5, 1.2),
         (-2.5, -2.0, 3.3), (2.5, -2.0, 3.3), (3.3, -1.1, 3.3), (3.3, 3.6, 3.3), (2.5, 4.4, 3.3), (-2.5, 4.4, 3.3), (-3.3, 3.6, 3.3), (-3.3, -1.1, 3.3)]
    with y.at(T(0, 0, .85)):
        y.armour(W, "IS_White", (2.6, 5.0), t=(.07, .16), ch=.035, detail=.5, spread=.1, mats=[("IS_Grey", .08)])
        y.cyl((0, 0, -.2), (0, 0, .12), 3.7, "IS_Dark", 32)
        for x in (-2.0, 2.0):                                                          # mantlets the barrels come out of
            y.box((x, -3.9, 1.55), (1.9, 1.6, 1.8), "IS_Dark", .12)
            y.ring([(x - 1.05, -4.72, .55), (x + 1.05, -4.72, .55), (x + 1.05, -4.72, 2.55), (x - 1.05, -4.72, 2.55)], .16, .12, "IS_Steel", .03)
        for s_ in (-1, 1):                                                             # sight boxes on the shoulders
            with y.at(T(s_ * 4.25, .7, 2.1)):
                y.armour([(a * .55, b_ * .8, c * .6) for a in (-1, 1) for b_ in (-1, 1) for c in (-1, 1)], "IS_Grey", (1.5, 2.5), t=(.04, .06), detail=0)
                y.box((s_ * .1, -.86, 0), (.7, .14, .6), "IS_Dark", .03)
                y.box((s_ * .1, -.94, 0), (.5, .04, .36), "IS_Glass", 0)
        y.box((.6, 1.4, 3.5), (1.9, 2.5, .5), "IS_White", .06)                          # roof hatch and rangefinder
        y.box((.6, 1.4, 3.8), (1.3, 1.8, .2), "IS_Grey", .05)
        y.cyl((-1.6, 2.6, 3.3), (-1.6, 2.6, 3.8), .5, "IS_Steel", 14)
        for i in range(4):
            y.box((-2.4 + i * 1.6, 5.15, 1.0), (1.0, .35, 1.0), "IS_Dark", .06)
        for s_ in (-1, 1):
            for i in range(3):
                y.box((s_ * 4.3, 1.9 + i * .55, .75), (.16, .3, .9), "IS_Steel", .03)
    out = {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, -2.8, 2.4), "Yaw")}
    for i, x in enumerate((-2.0, 2.0)):
        with p.at(T(x, 0, 0)):
            p.cyl((-.8, 0, 0), (.8, 0, 0), 1.0, "IS_Steel", 18, ch=.08)
        g = Kit(name + f"_Barrel{i + 1}")
        with g.at(T(x, -.9, 0)):
            barrel(g, 10.8, .52)
        out[f"Barrel{i + 1}"] = (g, (0, 0, 0), "Pitch")
    return out


def medium(name="IS_TurretMedium", white=True):
    """Twin deck gun, body 3.6 m, barrels 5.2 m."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    flatring(b, 2.0, .55, seg=28)
    W = [(-1.3, -1.7, 0), (1.3, -1.7, 0), (1.75, -.3, 0), (1.75, 1.6, 0), (1.1, 2.1, 0), (-1.1, 2.1, 0), (-1.75, 1.6, 0), (-1.75, -.3, 0),
         (-1.4, -1.8, .7), (1.4, -1.8, .7), (1.9, -.3, .8), (1.9, 1.7, .8), (-1.9, 1.7, .8), (-1.9, -.3, .8),
         (-1.0, -.7, 1.75), (1.0, -.7, 1.75), (1.3, .2, 1.85), (1.3, 1.4, 1.85), (-1.3, 1.4, 1.85), (-1.3, .2, 1.85)]
    m = "IS_White" if white else "IS_Grey"
    with y.at(T(0, 0, .5)):
        y.armour(W, m, (1.0, 2.2), t=(.04, .09), ch=.02, detail=.35)
        y.box((0, -1.75, .95), (2.2, .7, .8), "IS_Dark", .06)
        y.box((.5, .7, 1.95), (.8, 1.1, .25), "IS_Grey", .04)
        for s_ in (-1, 1):
            y.box((s_ * 1.95, .6, .95), (.22, 1.0, .7), "IS_Grey", .05)
            y.box((s_ * 2.07, .6, .95), (.05, .6, .35), "IS_Dark", .01)
    out = {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, -1.3, 1.45), "Yaw")}
    p.cyl((-1.05, 0, 0), (1.05, 0, 0), .42, "IS_Steel", 14)
    for i, x in enumerate((-.6, .6)):
        g = Kit(name + f"_Barrel{i + 1}")
        with g.at(T(x, -.4, 0)):
            barrel(g, 5.0, .17, .42, seg=12, gold=False)
        out[f"Barrel{i + 1}"] = (g, (0, 0, 0), "Pitch")
    return out


def light(name="IS_TurretLight"):
    """Rounded dark twin gun of the ribs and the shoulders: body 3 m, barrels 4.6 m, on a square foot."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    b.solid([(x * 1.9, z * 1.9, 0) for x in (-1, 1) for z in (-1, 1)] + [(x * 1.35, z * 1.35, .62) for x in (-1, 1) for z in (-1, 1)], "IS_White", .08)
    b.cyl((0, 0, .5), (0, 0, .78), 1.3, "IS_Steel", 24, ch=.05)
    for i in range(4):
        with b.at(R(0, 0, 90 * i) @ T(1.62, 0, .42) @ R(0, 38, 0)):
            b.box((0, 0, 0), (.5, 1.3, .06), "IS_Dark", .02)
    # body: a loaf with a round back
    pr = [(-1.0, 0), (1.0, 0), (1.18, .45), (1.05, 1.1), (.6, 1.45), (-.6, 1.45), (-1.05, 1.1), (-1.18, .45)]
    with y.at(T(0, 0, .7)):
        for (y0, y1, f, m) in ((-1.25, -.55, .86, "IS_Grey"), (-.55, .55, 1.0, "IS_Grey"), (.6, 1.5, .93, "IS_Grey")):
            y.solid([(x * f, yy, z * (.5 + .5 * f)) for x, z in pr for yy in (y0, y1)], m, .1)
        y.solid([(x * .8, 1.5, .1 + z * .85) for x, z in pr] + [(x * .45, 2.0, .3 + z * .55) for x, z in pr], "IS_Grey", .06)
        y.box((0, -.1, 1.5), (.5, 1.6, .16), "IS_Dark", .04)
        y.box((0, -1.3, .72), (1.75, .5, .75), "IS_Dark", .08)
        for s_ in (-1, 1):
            y.cyl((s_ * 1.0, 0, .55), (s_ * 1.32, 0, .55), .42, "IS_Steel", 14, ch=.05)
    out = {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, -1.0, 1.4), "Yaw")}
    p.cyl((-.8, 0, 0), (.8, 0, 0), .33, "IS_Steel", 12)
    for i, x in enumerate((-.42, .42)):
        g = Kit(name + f"_Barrel{i + 1}")
        with g.at(T(x, -.3, 0)):
            barrel(g, 4.4, .125, .4, seg=10, gold=False)
        out[f"Barrel{i + 1}"] = (g, (0, 0, 0), "Pitch")
    return out


def casemate(name="IS_Casemate"):
    """Ball mount for the broadside bay: a drum in a square shield, twin barrels one over the other. Points to -y."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    O = [(-1.6, -2.1), (1.6, -2.1), (2.2, -1.5), (2.2, 1.5), (1.6, 2.1), (-1.6, 2.1), (-2.2, 1.5), (-2.2, -1.5)]
    with b.at(R(90, 0, 0)):
        b.plate([(x, z, -.25) for x, z in O], .3, "IS_Dark", .08, .3)
        b.ring([(x, z, .05) for x, z in O], .42, .5, "IS_Grey", .07)
        for i in range(8):
            a = math.tau * i / 8 + .39
            with b.at(T(math.cos(a) * 2.0, math.sin(a) * 2.0, .55)):
                b.bolt(.08)
    y.cyl((0, 0, -1.45), (0, 0, 1.45), 1.15, "IS_Steel", 24, ch=.12)
    for z in (-1.1, -.55, .55, 1.1):
        y.lathe([(1.15, z - .06), (1.24, z - .04), (1.24, z + .04), (1.15, z + .06)], "IS_Grey", 24, None, .4, False)
    y.box((0, -1.05, 0), (.9, .6, 2.2), "IS_Dark", .08)
    p.cyl((-.55, 0, 0), (.55, 0, 0), .5, "IS_Steel", 14)
    out = {"": (b, (0, 0, 0), None), "Yaw": (y, (0, .1, 0), ""), "Pitch": (p, (0, -1.1, 0), "Yaw")}
    for i, z in enumerate((-.45, .45)):
        g = Kit(name + f"_Barrel{i + 1}")
        with g.at(T(0, -.2, z)):
            barrel(g, 4.6, .17, .45, seg=12, gold=False)
        out[f"Barrel{i + 1}"] = (g, (0, 0, 0), "Pitch")
    return out


def lance(name="IS_Lance", L=13.0):
    """Long fixed gun of the bow and the pods: breech block, ribbed jacket, thin tube with a glowing tip."""
    b, g = Kit(name), Kit(name + "_Barrel1")
    b.armour([(x * 1.0, yy, z * .9) for x in (-1, 1) for yy in (0, 3.2) for z in (-1, 1)], "IS_Dark", (1, 2), t=(.04, .08), detail=.3)
    b.box((0, -.3, 0), (1.5, .8, 1.3), "IS_Steel", .1)
    B = basis((0, 0, 0), (0, -1, 0))
    r = .5
    prof = [(r, .4), (r, 1.2)]
    for i in range(7):
        a = 1.2 + i * .42
        prof += [(r * 1.18, a + .04), (r * 1.18, a + .22), (r * .92, a + .26), (r * .92, a + .42)]
    prof += [(r * .7, 4.3), (r * .7, L * .58), (r * .85, L * .585), (r * .85, L * .64), (r * .5, L * .65), (r * .42, L * .93), (r * .6, L * .935), (r * .6, L - .05), (r * .5, L), (r * .3, L), (.01, L - .2)]
    m = ["IS_Steel"] * (len(prof) - 1)
    m[-1] = "IS_Hot"
    m[-2] = "IS_Hot"
    for i in range(len(prof)):
        if prof[i][1] > L * .57 and prof[i][1] < L * .63:
            m[i] = "IS_Bronze"
    g.lathe(prof, "IS_Steel", 16, B, .4, False, mats=m)
    for a in range(3):
        t = math.tau * a / 3 + .5
        g.cyl((math.cos(t) * .62, -1.0, math.sin(t) * .62), (math.cos(t) * .62, -4.6, math.sin(t) * .62), .08, "IS_Steel", 6, ch=0)
    return {"": (b, (0, 0, 0), None), "Barrel1": (g, (0, 0, 0), "")}


def flak(name="IS_Flak"):
    """Little hanging triple gun under the keel, covers everything below the ship."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    b.cyl((0, 0, 0), (0, 0, -.35), .8, "IS_Steel", 16)
    for s_ in (-1, 1):
        y.solid([(s_ * a, yy, z) for a in (.5, .72) for yy, z in ((-.7, -.3), (.6, -.3), (-.85, -1.2), (.1, -1.2))], "IS_Dark", .06)
    p.cyl((-.5, 0, 0), (.5, 0, 0), .34, "IS_Steel", 14)
    p.box((0, .35, 0), (.8, .8, .5), "IS_Dark", .08)
    out = {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, -.4, -.8), "Yaw")}
    for i, x in enumerate((-.35, 0, .35)):
        g = Kit(name + f"_Barrel{i + 1}")
        with g.at(T(x, -.2, 0)):
            barrel(g, 2.6, .08, .4, False, 8, False)
        out[f"Barrel{i + 1}"] = (g, (0, 0, 0), "Pitch")
    return out


# How each gun shoots. `like` is the RimWorld turret gun whose shell, warm-up, burst and cooldown it uses; `turn`, `tilt`
# (degrees a second), `recoil` (metres) and `range` (metres) are ours: the guns are bigger than anything in RimWorld.
# Hit points are those of the RimWorld turret `body`, times `bodyTimes`.
SPEC = {
    "heavy": dict(label="main gun", body="Turret_Mortar", bodyTimes=4, like="Gun_Mortar", turn=12, tilt=6, recoil=1.5, range=500, speedTimes=3, sound=dict(shot="IS_Shot_Heavy", turn="IS_Turret_Turn", reload="IS_Reload"),
                  yawPivot=(0, 0, 0), pitchPivot=(0, -2.8, 2.4), muzzles=[(-2.0, -11.7, 0), (2.0, -11.7, 0)]),
    "medium": dict(label="deck gun", body="Turret_Autocannon", bodyTimes=1, like="Gun_AutocannonTurret", turn=30, tilt=20, recoil=.6, range=400, speedTimes=3, sound=dict(shot="IS_Shot_Light"),
                   yawPivot=(0, 0, 0), pitchPivot=(0, -1.3, 1.45), muzzles=[(-.6, -5.4, 0), (.6, -5.4, 0)]),
    "light": dict(label="light turret", body="Turret_Autocannon", bodyTimes=1, like="Gun_AutocannonTurret", turn=60, tilt=45, recoil=.4, range=300, speedTimes=3, sound=dict(shot="IS_Shot_Light"),
                  yawPivot=(0, 0, 0), pitchPivot=(0, -1.0, 1.4), muzzles=[(-.42, -4.7, 0), (.42, -4.7, 0)]),
    "casemate": dict(label="broadside gun", body="Turret_Autocannon", bodyTimes=1, like="Gun_AutocannonTurret", turn=40, tilt=30, recoil=.5, range=400, speedTimes=3, sound=dict(shot="IS_Shot_Light"),
                     yawPivot=(0, .1, 0), pitchPivot=(0, -1.1, 0), muzzles=[(0, -4.8, -.45), (0, -4.8, .45)]),
    "lance": dict(label="lance", body="Turret_UraniumSlug", bodyTimes=1, like="Gun_UraniumSlugTurret", turn=0, tilt=0, recoil=.8, range=600, speedTimes=3, sound=dict(shot="IS_Shot_Lance"),
                  yawPivot=(0, 0, 0), pitchPivot=(0, 0, 0), muzzles=[(0, -13.0, 0)]),
    "flak": dict(label="keel gun", body="Turret_Mini", bodyTimes=1, like="Gun_AutocannonTurret", turn=90, tilt=70, recoil=.25, range=300, speedTimes=3, sound=dict(shot="IS_Shot_Light"),
                 yawPivot=(0, 0, 0), pitchPivot=(0, -.4, -.8), muzzles=[(-.35, -2.8, 0), (0, -2.8, 0), (.35, -2.8, 0)]),
}
