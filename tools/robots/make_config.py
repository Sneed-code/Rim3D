"""What the game must know about each robot's model, measured from the modelling scripts (cloud, after a model changes):

    blender -b --factory-startup -P tools/robots/make_config.py

Writes assets/robots.json (parts, what each part does, its pivot, muzzles, where it smokes and burns: RobotSubsystem),
assets/robots_art.json (the import list, GunArt) and each machine's measured shape in data/defs/Solids/Solids.json.
"""
import importlib
import json
import sys
from pathlib import Path

import bpy
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(HERE), str(ROOT / "tools/imperial")]

MACHINES = {"Robot_Picket": "picket", "Robot_Akrite": "akrite", "Drone_Magpie": "magpie", "Drone_Halcyon": "halcyon", "Drone_Buzzard": "buzzard",
            "Robot_Warden": "warden"}
NUMBERS = {   # what can't be read off the mesh
    "Robot_Picket": {"trackPitchM": 0.065},
    "Robot_Akrite": {"energy": True},
    "Robot_Warden": {"energy": True},
    "Drone_Magpie": {"rpm": 5200},
    "Drone_Halcyon": {"ringDegrees": 24, "gearDegrees": -84, "energy": True},
    "Drone_Buzzard": {"rpm": 1500, "ringDegrees": 30},
}
ROLES = (("track", None), ("recoil", "recoil"), ("barrels", "barrels"), ("spin", "spin"), ("tilt", "tilt"), ("gear", "gear"), ("leg", "leg"),
         ("wheel", "wheel"), ("scan", "scan"), ("sway", "sway"), ("vane", "vane"), ("heat", "heat"))
# Which parts make one solid piece (name starts); the thin and the moving bits (barrels, aerials, blades) are left out.
SOLID = {
    "Robot_Picket": [("Body", "Track", "Skirt"), ("Turret", "AmmoBox")],
    "Robot_Akrite": [("Leg", "Wheel"), ("Body", "Plate", "Fin"), ("Turret",)],
    "Robot_Warden": [("Leg", "Wheel"), ("Body",), ("Turret", "Plate"), ("Head",)],
    "Drone_Magpie": [("Body", "Arm")],
    "Drone_Halcyon": [("Body", "Gear", "Plate"), ("Ring",)],
    "Drone_Buzzard": [("Gear",), ("Body", "Cowl"), ("Pod",), ("DuctFL",), ("DuctFR",), ("DuctBL",), ("DuctBR",)],
}
CORNERS = 10


def role(name, info):
    if name.startswith("Track"):
        return "track", int(name[-1])
    if name == "Turret":
        return "yaw", 0
    if name == "Gun":
        return "pitch", 0
    for r, key in ROLES:
        if key and key in info:
            return r, info[key]
    return "", 0


def outline(points):
    """The convex outline from above with at most CORNERS corners."""
    p = sorted({(round(float(x), 3), round(float(y), 3)) for x, y in points})

    def half(q):
        h = []
        for c in q:
            while len(h) > 1 and (h[-1][0] - h[-2][0]) * (c[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (c[0] - h[-2][0]) <= 1e-7:
                h.pop()
            h.append(c)
        return h[:-1]
    h = half(p) + half(p[::-1])
    while len(h) > CORNERS:
        area = [abs((h[i][0] - h[i - 1][0]) * (h[(i + 1) % len(h)][1] - h[i - 1][1]) - (h[i][1] - h[i - 1][1]) * (h[(i + 1) % len(h)][0] - h[i - 1][0]))
                for i in range(len(h))]
        h.pop(int(np.argmin(area)))
    return h


robots, art, solids = {}, [], {}
for name, module in MACHINES.items():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    M = importlib.import_module(module).build()
    obs = M.finish()
    up = lambda p: [round(p[0], 4), round(p[1], 4), round(p[2] + M.lift, 4)]
    parts, verts = [], {}
    for n, p in M.parts.items():
        o = obs[n]
        v = np.empty(len(o.data.vertices) * 3)
        o.data.vertices.foreach_get("co", v)
        v = v.reshape(-1, 3)
        verts[n] = np.stack([v[:, 0], -v[:, 1], v[:, 2]], 1)     # nose to -Y in Blender: here x right (east), y ahead (north)
        r, amount = role(n, p.info)
        e = {"name": n}
        if r:
            e["role"] = r
        if p.parent:
            e["parent"] = p.parent
        e["pivot"] = up(p.pivot)
        if p.info.get("shed"):
            e["shed"] = p.info["shed"]
        if amount:
            e["amount"] = amount
        parts.append(e)
    every = np.concatenate(list(verts.values()))
    if name in ("Robot_Akrite", "Robot_Warden"):
        w = verts["WheelFL"]
        NUMBERS[name]["wheelRadiusM"] = round(float(w[:, 2].max() - w[:, 2].min()) / 2, 3)
    if name == "Robot_Picket":
        t = verts["TrackL0"][:, 0]
        NUMBERS[name]["trackWidthM"] = round(float(abs(t.max() + t.min())), 3)
    fx = {k: [up(q) for q in v] for k, v in M.fx.items()}
    robots[name] = {"art": name, "sizeM": round(float((every.max(0) - every.min(0))[:2].max()), 2), **NUMBERS[name],
                    "muzzles": [up(q) for _, q in M.muzzles], **fx, "parts": parts}
    hulls = []
    for group in SOLID[name]:
        g = np.concatenate([v for n, v in verts.items() if n.startswith(group)])
        lo, hi = round(float(max(0, g[:, 2].min())), 2), round(float(g[:, 2].max()), 2)
        h = outline(g[:, :2])
        hulls.append([round(c, 2) for z in (lo, hi) for x, y in h for c in (x, y, z)])
    solids[name] = {"defName": name, "source": "mesh", "hulls": hulls}
    raw = f"assets/raw/codex/{name}/{name}"
    art.append({"def": name, "credit": "Claude Opus 5.6 (our own model; scanned surfaces from ambientCG and Poly Haven, CC0)", "art": {
        "name": name, "fbx": raw + "_Game.fbx", "combine": True, "slotTextureDir": f"assets/raw/codex/{name}", "normalOpenGL": True, "nanite": True, "partNanite": True,
        "partFbx": [f"{raw}_{n}_Game.fbx" for n in M.parts if n != "Body"],
        "extraTextures": [f"assets/raw/codex/{name}/T_{name}_{m}{w}.png" for w in ("_Damaged", "_Burnt") for m in ("BaseColor", "ORM", "Normal") if (w, m) != ("_Burnt", "Normal")]}})
    print("ROBOTCONFIG", name, len(parts), "parts,", M.tris(), "triangles, size", [round(float(q), 2) for q in every.max(0) - every.min(0)])

(ROOT / "assets/robots.json").write_text(json.dumps({"comment": "Made by tools/robots/make_config.py from the models; read by RobotSubsystem. Metres: [ahead, left, up].", "robots": robots}, indent=1) + "\n", encoding="utf-8")
(ROOT / "assets/robots_art.json").write_text(json.dumps({
    "comment": "Guard robots and gun drones (docs/design/robots.md), made by tools/robots/make_config.py.",
    "prep": {n: {"kind": "building", "keepOrigin": True, "copyFiles": ["T_*_Damaged.png", "T_*_Burnt.png"], "parts": [p["name"] for p in r["parts"] if p["name"] != "Body"]} for n, r in robots.items()},
    "buildings": art}, indent=1) + "\n", encoding="utf-8")
p = ROOT / "data/defs/Solids/Solids.json"
lines = [s.rstrip(",") for s in p.read_text(encoding="utf-8").strip().splitlines()[1:-1] if s.strip()]
lines = [s for s in lines if json.loads(s)["defName"] not in solids] + ["  " + json.dumps(s, separators=(",", ":")) for s in solids.values()]
p.write_text("[\n" + ",\n".join(lines) + "\n]\n", encoding="utf-8")
print("ROBOTCONFIG done")
