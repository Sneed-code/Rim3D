#!/usr/bin/env python3
"""Lays Astra's finished colony furniture and machines out the way tools/codex_prep.py reads models: <Name>/<Name>.glb, with the
shared pictures in CB_Textures/ (docs/design/colony-basics.md). Runs in the cloud, once per delivery.

    python3 tools/colony_basics/pack.py <delivered folder: pieces/ textures/ reports/> <new folder>

It also turns the bulbs into the game's own lamps (tools/lamps, docs/design/lamps.md) and writes tools/colony_basics/pieces.json, the facts
wire.py needs. The delivered folder stays as it is.
"""
import json
import math
import os
import re
import shutil
import struct
import sys
import tempfile

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "lamps"))
import fit  # noqa: E402

# Vent: made for a hole in thin air; the game's vent goes right through a 0.25 m wall and stays as it is. ServerRack: the ruined racks of old
# sites (SX_RackOpen, SX_RackGutted) draw with the older model's pictures, so that one stays.
SKIP = {"Vent", "ServerRack"}
LAMPS = {"FloodLight", "SunLamp", "OrbitalTradeBeacon", "BandNode", "ToxifierGenerator", "StandingLamp", "ShipLandingBeacon"}
BULB = {"StandingLamp": "FT_N_FrostedGlass", "ShipLandingBeacon": "FT_N_ShipLandingBeacon_Bulb"}  # a bulb modelled in plain milky glass: the lamp finder knows it by this slot
# Modelled with the barrel to +X; the game's turrets look north at rest, Blender's -Y, like every other building's front.
TURN = {"Turret_Mini", "Turret_Autocannon", "Turret_UraniumSlug", "Turret_RocketswarmLauncher", "Turret_Mortar", "FoamTurret"}
SHARED = "CB_Textures"
# See-through materials become shared ones with their opacity in the picture, as codex_prep.py wants a shared kit's: (slot, opacity, tint).
CLEAR = {"FT_N_Glass": [("FT_N_ClearGlass", 0.09, (1, 1, 1))],
         "FT_N_Fluid": [("FT_N_ClearFluid", 0.48, (1, 1, 1)), ("FT_N_ThinFluid", 0.19, (1, 1, 1)), ("FT_N_RedFluid", 0.48, (1, 0.39, 0.24)),
                        ("FT_N_AmberFluid", 0.74, (1, 0.36, 0.23)), ("FT_N_DarkRedFluid", 0.69, (0.62, 0.045, 0.12))],
         "FT_N_AmberVessel": [("FT_N_ClearAmber", 0.35, (1, 1, 1))],
         "FT_N_FrostedGlass": [("FT_N_ClearFrosted", 0.35, (1, 1, 1))]}
# Of two reports with the same piece the later job counts: the remade guns and the finishing round.
LAST = ("B8_finish", "B6R_guns", "E1R_fix")


def edit(path, change):
    """Rewrites a GLB's description; the shape data stays byte for byte."""
    raw = open(path, "rb").read()
    size = struct.unpack("<I", raw[12:16])[0]
    doc = json.loads(raw[20:20 + size])
    change(doc)
    text = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    rest = raw[20 + size:]
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 20 + len(text) + len(rest)) + struct.pack("<I4s", len(text), b"JSON") + text + rest)


def clear_slot(m):
    q = m["pbrMetallicRoughness"].get("baseColorFactor", [1, 1, 1, 1])
    return min(CLEAR[m["name"]], key=lambda c: abs(c[1] - q[3]) + sum(abs(a - b) for a, b in zip(c[2], q)))[0]


def clear_pictures(src, out):
    for name, made in CLEAR.items():
        if not os.path.exists(os.path.join(src, f"T_{name}_BaseColor.png")):
            continue
        for slot, alpha, tint in made:
            for kind in ("BaseColor", "Normal", "ORM"):
                im = Image.open(os.path.join(src, f"T_{name}_{kind}.png")).convert("RGB").resize((1024, 1024), Image.LANCZOS)
                if kind == "BaseColor":
                    # The factor counts in light, the picture is sRGB.
                    im = im.point([round(v * t ** (1 / 2.2)) for t in tint for v in range(256)])
                    im.putalpha(round(alpha * 255))
                im.save(os.path.join(out, f"T_{slot}_{kind}.png"))


def plain_slots(d):
    """`FT_N_Stuff_X` marks what is made of the player's chosen material; the game does not tint models by it yet, so it is drawn as `FT_N_X`
    and shares that slot's pictures. The delivered files keep the marks."""
    first, to = {}, {}
    for i, m in enumerate(d["materials"]):
        m["name"] = m["name"].replace("_Stuff_", "_")
        if m.get("alphaMode") == "BLEND":
            m["name"] = clear_slot(m)
        to[i] = first.setdefault(m["name"], i)
    for mesh in d["meshes"]:
        for p in mesh["primitives"]:
            p["material"] = to[p["material"]]


def quarter_turn(d):
    """Everything under one node that turns +X to Blender's -Y (glTF's +Z)."""
    for s in d["scenes"]:
        d["nodes"].append({"name": "Turn", "rotation": [0, -math.sqrt(0.5), 0, math.sqrt(0.5)], "children": s["nodes"]})
        s["nodes"] = [len(d["nodes"]) - 1]


def main():
    src, out = sys.argv[1:3]
    facts = {}
    reports = sorted(os.listdir(os.path.join(src, "reports")), key=lambda f: next((LAST.index(k) + 1 for k in LAST if k in f), 0))
    for f in reports:
        if f.endswith(".json"):
            for e in json.load(open(os.path.join(src, "reports", f))):
                facts[e["name"]] = e
    os.makedirs(os.path.join(out, SHARED), exist_ok=True)
    table, used = {}, set()
    for f in sorted(os.listdir(os.path.join(src, "pieces"))):
        name = f[:-4]
        if name in SKIP:
            continue
        with tempfile.TemporaryDirectory() as tmp:
            glb = os.path.join(tmp, f)
            shutil.copyfile(os.path.join(src, "pieces", f), glb)
            if name in BULB:
                edit(glb, lambda d: [m.update(name="BULBGLASS") for m in d["materials"] if m["name"] == BULB[name]])
            lamps = 0
            if name in LAMPS:
                lit = os.path.join(tmp, "lit", f)
                os.makedirs(os.path.dirname(lit))
                lamps = fit.fit(glb, lit, name)
                if not lamps:
                    raise SystemExit(f"{name}: no lamp found, though it should have one")
                glb = lit
            clear = []

            def change(d):
                plain_slots(d)
                if name in TURN:
                    quarter_turn(d)
                for i in d.get("images", []):
                    if "uri" in i:
                        i["uri"] = f"../{SHARED}/" + os.path.basename(i["uri"])
                        used.add(os.path.basename(i["uri"]))
                clear.extend(m["name"] for m in d["materials"] if m.get("alphaMode") in ("BLEND", "MASK"))

            edit(glb, change)
            os.makedirs(os.path.join(out, name), exist_ok=True)
            shutil.copyfile(glb, os.path.join(out, name, f))
        e = facts[name]
        row = {"size": e["size"]}
        if not e.get("frame"):
            row["kind"] = "item"  # what lies in stacks: no half-built look
        if e.get("clips"):
            row["parts"] = [p if isinstance(p, str) else p["name"] for p in e["parts"]]
        if clear:
            row["clear"] = True
        if lamps:
            row["lamps"] = lamps
        slots = [s for s in e.get("sockets", []) if isinstance(s, dict) and re.fullmatch(r"Slot\d+", s["name"])]
        if slots:
            row["slots"] = [{"at": s["at"], "size": [round(v, 3) for v in s["size"]]} for s in slots]
        if e.get("stuff_materials"):
            row["stuff"] = e["stuff_materials"]
        for p in e["parts"]:
            if name == "WatermillGenerator" and p["name"] == "Wheel":
                row["wheel"] = p["pivot"]
        table[name] = row
    for t in sorted(os.listdir(os.path.join(src, "textures"))):
        if t in used:
            shutil.copyfile(os.path.join(src, "textures", t), os.path.join(out, SHARED, t))
    clear_pictures(os.path.join(src, "textures"), os.path.join(out, SHARED))
    with open(os.path.join(HERE, "pieces.json"), "w") as f:
        f.write("{\n" + ",\n".join(f" {json.dumps(k)}: {json.dumps(v)}" for k, v in table.items()) + "\n}\n")
    print(f"{len(table)} models, {len(used)} pictures -> {out}")


if __name__ == "__main__":
    main()
