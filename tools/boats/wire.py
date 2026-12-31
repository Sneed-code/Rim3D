#!/usr/bin/env python3
"""Boats, fishing gear and fish: puts the models into the game's data (docs/design/boats.md "Models").

    python3 tools/boats/wire.py <Rim3D_Codex folder with BO_facts.json> [<credits.json of the fish scans>]

Writes their entries in assets/codex_art.json, the boats' moving parts in assets/aircraft.json, the solid shapes of the gear in
data/defs/Solids/Solids.json and, given the credits, the scans' in assets/manifest.json. Run it again after export_boats.py.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OURS = "Claude (our own model; scanned surfaces from Poly Haven and ambientCG, CC0)"
GEAR = ("Jetty", "FishTrap", "FishNet", "Slipway")
# Hands, feet and hips of whoever is at the helm: metres forward, left, up.
RIDERS = {
    "Boat_Dugout": {"seatM": [-1.1, 0, .42], "footLM": [-.52, .15, .13], "footRM": [-.55, -.15, .13], "handLM": [-.87, -.40, .84], "handRM": [-.62, -.43, .55]},
    "Boat_Fishing": {"seatM": [1.0, -.25, 1.15], "footLM": [1.40, -.11, .43], "footRM": [1.40, -.39, .43], "handLM": [1.42, -.05, 1.43], "handRM": [1.42, -.45, 1.43]},
    "Boat_Cargo": {"seatM": [-4.6, -.4, 3.0], "footLM": [-4.22, -.26, 2.48], "footRM": [-4.22, -.54, 2.48], "handLM": [-4.19, -.15, 3.38], "handRM": [-4.19, -.65, 3.38]},
}
ROLES = {
    "Paddle": {"role": "stroke", "axis": [0, 1, 0], "full": 16},
    "Rudder": {"role": "steer", "axis": [0, 0, 1], "full": -1},
    "Propeller": {"role": "spin", "axis": [1, 0, 0], "rpm": 420},
    "Helm": {"role": "steer", "axis": [1, 0, 0], "full": -5},
    "Glass": {"role": "glass", "axis": [0, 0, 1]},
}


def load(path):
    with open(os.path.join(ROOT, path)) as f:
        return json.load(f)


def main():
    with open(os.path.join(sys.argv[1], "BO_facts.json")) as f:
        facts = json.load(f)
    fish = sorted(n for n in os.listdir(sys.argv[1]) if n.startswith("Fish_"))
    credits = {}
    if len(sys.argv) > 2:
        with open(sys.argv[2]) as f:
            credits = json.load(f)

    art = load("assets/codex_art.json")
    mine = lambda n: n in GEAR or n.startswith(("Boat_", "Fish_"))
    art["buildings"] = [b for b in art["buildings"] if not mine(b.get("def", ""))]
    art["prep"] = {k: v for k, v in art["prep"].items() if not mine(k)}
    shared = {"combine": True, "slotTextureDir": "assets/raw/codex/BO_Textures", "sharedMaterialDir": "/Game/Rim3D/Generated/Boats/Materials", "normalOpenGL": True, "nanite": True}
    for n in facts:
        parts = facts[n]["parts"]
        art["prep"][n] = {"kind": "building", "turn": "none", "keepOrigin": True, "sharedSlots": "BO_Textures", **({"parts": parts} if parts else {})}
        for q in [""] + ["_" + q for q in parts]:
            art["buildings"].append({"def": n, "credit": OURS, "art": {"name": n + q, "fbx": f"assets/raw/codex/{n}/{n}{q}_Game.fbx", **shared}})
    for n in fish:
        art["prep"][n] = {"kind": "item", "turn": "none", "keepOrigin": True}
        c = credits.get(n[5:], {})
        old = next((b["credit"] for b in load("assets/codex_art.json")["buildings"] if b.get("def") == n), "")
        art["buildings"].append({"def": n, "credit": f"{c['title']} by {c['by']}, CC-BY 4.0, {c['url']} (made smaller by tools/boats/fish_prep.py)" if c else old,
                                 "art": {"name": n, "fbx": f"assets/raw/codex/{n}/{n}_Game.fbx", "combine": True, "slotTextureDir": f"assets/raw/codex/{n}", "normalOpenGL": True}})
    with open(os.path.join(ROOT, "assets/codex_art.json"), "w") as f:
        f.write(json.dumps(art, indent=1))

    path = os.path.join(ROOT, "assets/aircraft.json")
    with open(path) as f:
        text = f.read()
    text = re.sub(r',\n    "Boat_\w+": \{.*?\n    \}(?=,\n|\n)', "", text, flags=re.S)
    rows = []
    for n, rider in RIDERS.items():
        lo, hi = facts[n]["box"]
        parts = []
        for q in facts[n]["parts"]:
            x, y, z = facts[n]["pivots"].get(q, (0, 0, 0))
            parts.append({"name": q, **ROLES[q], "pivotCm": [round(100 * x, 1), round(-100 * y, 1), round(100 * z, 1)]})
        rows.append(f',\n    "{n}": {{\n      "art": "{n}", "noseYaw": 0, "groundLiftCm": 0, "boxSizeM": {json.dumps([round(hi[i] - lo[i], 1) for i in range(3)])}, "muzzlesCm": [],\n'
                    f'      "dust": {{"fromHeightM": 0, "perSecond": 0, "radiusM": 1}},\n      "rider": {json.dumps(rider)},\n      "parts": [\n        '
                    + ",\n        ".join(json.dumps(p) for p in parts) + "\n      ]\n    }")
    end = re.search(r"\n  \}\s*\}\s*$", text)
    text = text[:end.start()] + "".join(rows) + text[end.start():]
    json.loads(text)
    with open(path, "w") as f:
        f.write(text)

    path = os.path.join(ROOT, "data/defs/Solids/Solids.json")
    with open(path) as f:
        lines = f.read().split("\n")
    rest = [k for k in lines[1:] if k.strip() not in ("", "]") and not any(f'"defName":"{n}"' in k for n in GEAR)]
    for n in GEAR:
        if facts[n]["hulls"]:                       # the sim's y is the model's turned round
            rest.append("  " + json.dumps({"defName": n, "source": "mesh", "hulls": [[c for q in h for c in (q[0], -q[1], q[2])] for h in facts[n]["hulls"]]}, separators=(",", ":")))
    rest = [k.rstrip().rstrip(",") for k in rest]
    with open(path, "w") as f:
        f.write("[\n" + ",\n".join(rest) + "\n]\n")

    if credits:
        m = load("assets/manifest.json")
        m["assets"] = [a for a in m["assets"] if not a["name"].startswith(("Real fish scans", "Boats and fishing gear"))]
        m["assets"].append({"name": "Boats and fishing gear (our own models)", "source": "tools/boats/ (hulls.py, gear.py, make_textures.py); surfaces start from Poly Haven and ambientCG scans",
                            "licence": "ours; the scans CC0", "version": "2026-12-24", "installedTo": "Rim3D_Codex/<Boat_*, Jetty, FishTrap, FishNet, Slipway, BO_Textures>, then the codex-models and codex-art steps",
                            "usedFor": "docs/design/boats.md, docs/design/fishing.md", "reinstall": "unpack project files 3rk0iu/boats-pack.tar.gz.part-* into Rim3D_Codex, or run the scripts again"})
        m["assets"].append({"name": "Real fish scans", "source": "ffishAsia-and-floraZia and others on Sketchfab, by way of the Objaverse data set on Hugging Face",
                            "licence": "CC-BY 4.0, credit each author", "version": "2026-12-24",
                            "credits": [f"{n}: \"{c['title']}\" by {c['by']}, {c['url']}" for n, c in sorted(credits.items())],
                            "installedTo": "Rim3D_Codex/Fish_<Name>, then the codex-models and codex-art steps", "usedFor": "every caught fish (docs/design/fishing.md)",
                            "reinstall": "project files 3rk0iu/boats-pack.tar.gz.part-*, or tools/boats/fish_prep.py on the downloaded scans"})
        with open(os.path.join(ROOT, "assets/manifest.json"), "w") as f:
            f.write(json.dumps(m, indent=2, ensure_ascii=False) + "\n")
    print(len(facts), "models,", len(fish), "fish")


if __name__ == "__main__":
    main()
