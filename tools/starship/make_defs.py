#!/usr/bin/env python3
"""Writes the starship's guns and pieces for the sim from the model itself: data/defs/ShipGuns/Starship.json and
data/defs/Ships/Starship.json (the shape tools/imperial/make_defs.py writes for the imperial cruiser).

    python3 tools/starship/make_defs.py
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(1, os.path.join(HERE, "..", "imperial"))
import bpy  # noqa: E402,F401 (mathutils comes with it)
import mathutils  # noqa: E402
import hull  # noqa: E402

DEFS = os.path.join(HERE, "..", "..", "data", "defs")
# Shell, warm-up, burst and cooldown come from the RimWorld turret gun each is `like`; the rest is ours.
SPEC = {
    "SS_GunHeavy": dict(label="roof gun", like="Gun_UraniumSlugTurret", body="Turret_UraniumSlug", bodyTimes=4, turn=20, tilt=10, recoil=.9, range=220,
                        yawPivot=(0, 0, 0), pitchPivot=(0, -1.4, 1.5), muzzles=[(-.62, -7.0, 0), (.62, -7.0, 0)], sound={"shot": "IS_Shot_Heavy", "turn": "IS_Turret_Turn", "reload": "IS_Reload"}),
    "SS_GunAuto": dict(label="twin autocannon", like="Gun_AutocannonTurret", body="Turret_Autocannon", bodyTimes=2, turn=60, tilt=45, recoil=.35, range=140,
                       yawPivot=(0, 0, 0), pitchPivot=(0, 0, 1.02), muzzles=[(-.3, -3.0, 0), (.3, -3.0, 0)], sound={"shot": "Shot_Autocannon"}),
    "SS_GunPoint": dict(label="point defence gun", like="Gun_Minigun", body="Turret_Mini", bodyTimes=3, turn=150, tilt=110, recoil=.02, range=90,
                        yawPivot=(0, 0, 0), pitchPivot=(0, 0, 1.0), muzzles=[(0, -1.45, 0)], sound={"shot": "AG_Shot_Minigun"}),
    "SS_GunMissile": dict(label="missile rack", like="Gun_TripleRocketLauncher", body="Turret_RocketswarmLauncher", bodyTimes=2, turn=40, tilt=30, recoil=0, range=200,
                          yawPivot=(0, 0, 0), pitchPivot=(0, 0, 1.25), muzzles=[(-.735 + i * .49, -1.55, z) for z in (.385, -.145) for i in range(4)], sound={"shot": "Shot_Rocket"}),
}
# The ship as boxes no gun may fire through, kept inside the drawn hull (x0, y0, z0, x1, y1, z1).
BLOCKS = [(-4.2, 2, 3.6, 4.2, 12, 6.6), (-3.6, 7, 6.6, 3.6, 18, 10.6), (-5.6, 12, 3.6, 5.6, 40, 10.6), (-6.0, 40, 3.4, 6.0, 64, 10.2),
          (7.4, 40, 4.6, 12.8, 62, 9.8), (-12.8, 40, 4.6, -7.4, 62, 9.8)]


# What else can be shot off, with the hit points of the RimWorld thing it is most like, so many times over (ours).
LOOSE = (("SS_Engine", "ShipEngine", 20), ("SS_Mast", "CommsConsole", 1))


def r(v, n=3):
    return [round(float(x), n) + 0.0 for x in v]


def place(m):
    p, _, s = m.decompose()
    size = abs(s.x)
    mirror = m.to_3x3().determinant() < 0
    q = m.to_3x3() * (1 / size)
    if mirror:  # x first, then the turn
        q = q @ mathutils.Matrix.Diagonal((-1, 1, 1))
    return r(p), r([math.degrees(a) for a in q.to_euler("XYZ")], 2), round(size, 4), mirror


def box_of(points):
    return r([min(p[i] for p in points) for i in range(3)], 2) + r([max(p[i] for p in points) for i in range(3)], 2)


def gun_box(parts):
    """The gun's body at rest, barrels left out."""
    points = []
    for name, (k, piv, par) in parts.items():
        if name.startswith("Barrel") or not k.v:
            continue
        o = mathutils.Vector(piv)
        while par:
            o += mathutils.Vector(parts[par][1])
            par = parts[par][2]
        points += [v + o for v in k.v]
    return box_of(points)


def write(kind, rows):
    out = []
    for row in rows:
        parts = []
        for k, v in row.items():
            if isinstance(v, list) and v and isinstance(v[0], (dict, list)):
                parts.append(f'  "{k}": [\n' + ",\n".join("   " + json.dumps(x) for x in v) + "\n  ]")
            else:
                parts.append(f'  "{k}": {json.dumps(v)}')
        out.append(" {\n" + ",\n".join(parts) + "\n }")
    with open(os.path.join(DEFS, kind, "Starship.json"), "w", newline="\n") as f:
        f.write("[\n" + ",\n".join(out) + "\n]\n")


def leg_solids(pieces):
    """Foot pad and strut of every landing leg (hull.leg) as they stand on the ground, in the frame of data/defs/Solids."""
    pad = ([(-.68, -1.0), (.68, -1.0), (.68, 1.0), (-.68, 1.0)], 0, .36)
    strut = ([(-.10, -.43), (.95, -.43), (1.32, -.10), (1.32, .10), (.95, .43), (-.10, .43)], .3, 2.3)
    out = []
    for n, m, _ in pieces:
        if n == "SS_Leg":
            x, y, side = m.translation.x, m.translation.y, -1 if m.to_3x3().determinant() < 0 else 1
            for dx, (corners, lo, hi) in ((.55, pad), (0, strut)):
                out.append([c for z in (lo, hi) for a, b in corners for c in (round(x + side * (a + dx), 3), round(35 - y - b, 3), z)])
    return out


def main():
    rows = []
    for name, s in SPEC.items():
        rows.append({"defName": name, "label": s["label"], "source": "Rim3D", "visual": {"model": name, "sound": s["sound"]}, "like": s["like"], "body": s["body"],
                     "bodyTimes": s["bodyTimes"], "box": gun_box(hull.GUNS[name]()), "turnSpeed": s["turn"], "tiltSpeed": s["tilt"], "recoil": s["recoil"], "range": s["range"],
                     "speedTimes": 1, "yawPivot": list(s["yawPivot"]), "pitchPivot": list(s["pitchPivot"]), "muzzles": [list(m) for m in s["muzzles"]],
                     "ours": ["bodyTimes", "turnSpeed", "tiltSpeed", "recoil", "range: RimWorld has no armed ships", "like: shell, warm-up, burst and cooldown are that RimWorld gun's; every barrel keeps its own cooldown"]})
    write("ShipGuns", rows)
    pieces, guns = hull.layout()
    loose = [{"piece": n, "body": b, "bodyTimes": t, "box": box_of([v for f in k.f for v in (k.v[i] for i in f)])} for n, b, t in LOOSE for k in (hull.PIECES[n](),)]
    loose[0]["box"][0], loose[0]["box"][5] = 7.2, 11.0                                      # without its pylons, which reach into the hull, and the gun's feet
    placed = []
    for n, m, section in pieces:
        at, turn, size, mirror = place(m)
        placed.append({"piece": n, "at": at, "turn": turn, "size": size, "mirror": mirror, "section": section})
    mounts = []
    for n, m, yaw, pitch, tag in guns:
        limits = list(yaw)
        if m.to_3x3().determinant() < 0:  # a mirrored mount: the gun itself is not mirrored, its limits are
            m = m @ mathutils.Matrix.Diagonal((-1, 1, 1, 1))
            limits = [-yaw[1], -yaw[0]]
        at, turn, size, mirror = place(m)
        assert not mirror, tag
        mounts.append({"name": tag, "gun": n, "at": at, "turn": turn, "size": size, "yaw": limits, "pitch": list(pitch), "pilot": tag in ("Roof", "Missiles", "Chin"), "guards": tag == "Chin"})
    write("Ships", [{"defName": "Starship", "label": "colony starship", "source": "Rim3D", "visual": {"sound": {"loop": "IS_Engine_Loop"}}, "size": [28, 70, 16],
                     "guns": mounts, "blocks": [list(b) for b in BLOCKS], "loose": loose, "pieces": placed,
                     "ours": ["everything: sneed's flyable ship of 2026-12-23 (docs/design/starship.md)"],
                     "note": "Written by tools/starship/make_defs.py; do not edit by hand. Metres in the ship's own frame: x to port, y from the bow aft, z up from the ground it stands on. Guns point to -y at rest."}])
    write("Solids", [{"defName": "Starship_Colony", "source": "parts", "hulls": leg_solids(pieces),
                      "note": "Written by tools/starship/make_defs.py: its landing legs, foot and strut. Metres: x to port, y ahead of the ship's middle, z up. The hull is over everybody's head."}])
    print(len(placed), "pieces", len(mounts), "guns")


if __name__ == "__main__":
    main()
