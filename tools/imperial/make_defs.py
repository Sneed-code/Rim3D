#!/usr/bin/env python3
"""Writes the ship's data from the same rule the pictures use: data/defs/ShipGuns/ImperialShip.json (kinds of gun) and
data/defs/Ships/ImperialShip.json (where every piece and gun sits, the boxes no gun may shoot through).

    python3 tools/imperial/make_defs.py
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402,F401 (mathutils comes with it)
import mathutils  # noqa: E402
import guns  # noqa: E402
import ship  # noqa: E402

DEFS = os.path.join(HERE, "..", "..", "data", "defs")
NAMES = {"heavy": "IS_TurretHeavy", "medium": "IS_TurretMedium", "light": "IS_TurretLight", "casemate": "IS_Casemate", "lance": "IS_Lance", "flak": "IS_Flak"}


def r(v, n=3):
    return [round(float(x), n) + 0.0 for x in v]


def place(m):
    """Position, turn (degrees about x, y, z, applied in that order), size; size x is negative for a mirrored piece."""
    p, _, s = m.decompose()
    size = abs(s.x)
    mir = m.to_3x3().determinant() < 0
    q = m.to_3x3() * (1 / size)
    if mir:                                                                             # mirror x first, then turn
        q = q @ ship.S(-1, 1, 1).to_3x3()
    e = q.to_euler("XYZ")
    return r(p), r([math.degrees(a) for a in e], 2), round(size, 4), mir


# What can be shot off besides the guns: hit points of the RimWorld building `body`, times `times` (ours).
LOOSE = {"mast": ("CommsConsole", 1), "mast_small": ("OrbitalTradeBeacon", 1), "dome": ("GroundPenetratingScanner", 1), "radar": ("LongRangeMineralScanner", 1),
         "solar": ("SolarGenerator", 1)}


def box_of(kits):
    """Measured box (lo, hi) round some kits: [(kit, offset)]."""
    P = [v + mathutils.Vector(o) for k, o in kits for v in k.v]
    return r([min(p[i] for p in P) for i in range(3)], 2) + r([max(p[i] for p in P) for i in range(3)], 2)


def gun_box(key):
    """The gun's body at rest, barrels left out."""
    g = ship.GUNS[key]()
    out = []
    for name, (k, piv, par) in g.items():
        if name.startswith("Barrel") and key != "lance" or not k.v:
            continue
        o = mathutils.Vector(piv)
        while par:
            o += mathutils.Vector(g[par][1])
            par = g[par][2]
        out.append((k, o))
    return box_of(out)


def write(kind, rows):
    os.makedirs(os.path.join(DEFS, kind), exist_ok=True)
    with open(os.path.join(DEFS, kind, "ImperialShip.json"), "w", newline="\n") as f:
        f.write(dump(rows))


def dump(rows):
    out = []
    for row in rows:
        parts = []
        for k, v in row.items():
            if isinstance(v, list) and v and isinstance(v[0], (dict, list)):
                parts.append(f'  "{k}": [\n' + ",\n".join("   " + json.dumps(x) for x in v) + "\n  ]")
            else:
                parts.append(f'  "{k}": {json.dumps(v)}')
        out.append(" {\n" + ",\n".join(parts) + "\n }")
    return "[\n" + ",\n".join(out) + "\n]\n"


def main():
    rows = []
    for key, s in guns.SPEC.items():
        rows.append({"defName": NAMES[key], "label": s["label"], "source": "Rim3D", "visual": {"model": NAMES[key], "sound": s["sound"]}, "like": s["like"], "body": s["body"], "bodyTimes": s["bodyTimes"], "box": gun_box(key), "turnSpeed": s["turn"], "tiltSpeed": s["tilt"],
                     "recoil": s["recoil"], "range": s["range"], "speedTimes": s["speedTimes"], "yawPivot": list(s["yawPivot"]), "pitchPivot": list(s["pitchPivot"]), "muzzles": [list(m) for m in s["muzzles"]],
                     "ours": ["bodyTimes", "turnSpeed", "tiltSpeed", "recoil", "range: RimWorld has no ship this size (500 for the main gun is the mortar's own)", "speedTimes: how much faster the shell flies than from the small gun", "like: shell, warm-up, burst and cooldown are that RimWorld gun's; every barrel keeps its own cooldown"]})
    write("ShipGuns", rows)
    pieces, gs, d = ship.layout()
    P = []
    for n, m in pieces:
        p, e, size, mir = place(m)
        P.append({"piece": n, "at": p, "turn": e, "size": size, "mirror": mir})
    G = []
    for n, m, yaw, pitch, tag in gs:
        p, e, size, mir = place(m)
        assert not mir, tag
        G.append({"name": tag, "gun": NAMES[n], "at": p, "turn": e, "size": size, "yaw": list(yaw), "pitch": list(pitch)})
    K = [{"piece": n, "body": b, "bodyTimes": t, "box": box_of([(ship.PIECES[n](), (0, 0, 0))])} for n, (b, t) in LOOSE.items()]
    B = [r(a, 2) + r(b, 2) for a, b in ship.blocks(d)]
    write("Ships", [{"defName": "ImperialShip", "label": "imperial cruiser", "source": "Rim3D", "visual": {"sound": {"loop": "IS_Engine_Loop"}},
                     "size": [59.2, 181.6, 74.8], "guns": G, "blocks": B, "loose": K, "pieces": P,
                     "ours": ["everything: sneed's picture of 2026-12-22, measured from the people in its hangar"],
                     "note": "Written by tools/imperial/make_defs.py; do not edit by hand. Metres in the ship's own frame: x to port, y from the bow aft, z up, z = 0 the lower edge of the hull's side. Guns point to -y at rest."}])
    print(len(P), "pieces", len(G), "guns", len(B), "boxes")


if __name__ == "__main__":
    main()
