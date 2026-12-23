"""Remnant cluster kit: writes the game's source files and wires them in.

    python3 -I tools/clusters/export_kit.py <textures> <Rim3D_Codex folder>

One GLB a piece (moving parts named <Piece>_<Part>, origin on the joint; materials are names only), the shared maps once in
<out>/RC_Textures (tools/codex_prep.py takes them from there), then in the repo: the pieces' `visual` in
data/defs/Things/RemnantCluster.json, their lines in data/defs/Solids/Solids.json and their entries in assets/codex_art.json.
"""
import json
import os
import shutil
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "robotics")]
import pieces  # noqa: E402
import rflib  # noqa: E402
import export as RF  # noqa: E402

MESH = "/Game/Rim3D/Generated/Buildings/{p}/SM_{p}.SM_{p}"
PART = "/Game/Rim3D/Generated/Buildings/{p}/{p}_{q}_Game.{p}_{q}_Game"
STEEL = {"build": "SP_Build_Steel", "hit": "SP_Hit_SteelPanel", "break": "SP_Break_Prop", "debris": "SP_Debris_Steel"}


def textures(tex, out):
    d = os.path.join(out, "RC_Textures")
    os.makedirs(d, exist_ok=True)
    for f in sorted(os.listdir(tex)):
        if f.startswith("T_RC_") and f.endswith(".png"):
            shutil.copyfile(os.path.join(tex, f), os.path.join(d, f))
    for name, (c, _) in rflib.GLOW.items():
        if name.startswith("RC_") and not os.path.exists(f"{d}/T_{name}_Emissive.png"):   # an even light; the hot ones have pictures
            for kind in ("BaseColor", "Emissive"):
                RF.png(f"{d}/T_{name}_{kind}.png", [RF.srgb(v) for v in c])
            RF.png(f"{d}/T_{name}_ORM.png", (255, 128, 0))
    c, r = rflib.FLAT[pieces.LENS]
    RF.png(f"{d}/T_{pieces.LENS}_BaseColor.png", [RF.srgb(v) for v in c])
    RF.png(f"{d}/T_{pieces.LENS}_ORM.png", (255, round(r * 255), 0))


def export(p, out):
    obs = p.build()
    RF.axis_of = lambda part: pieces.SPIN[p.name][part]
    RF.animate(p, obs)
    d = os.path.join(out, p.name)
    os.makedirs(d, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=f"{d}/{p.name}.glb", export_format="GLB", export_yup=True, export_image_format="NONE", export_materials="EXPORT",
                              export_animation_mode="NLA_TRACKS", export_force_sampling=True, export_optimize_animation_size=False, export_tangents=False)
    high = max((o.matrix_world @ v.co).z for o in obs.values() for v in o.data.vertices)
    return {"parts": [q for q in obs if q], "high": round(high, 2), "clips": list(p.anims), "hulls": p.solids}


def wire(facts):
    path = os.path.join(ROOT, "data", "defs", "Things", "RemnantCluster.json")
    with open(path) as f:
        lines = f.read().split("\n")
    for i, line in enumerate(lines):
        q = line.strip().rstrip(",")
        if not q.startswith("{") or json.loads(q)["defName"] not in facts:
            continue
        d = json.loads(q)
        n, k = d["defName"], facts[d["defName"]]
        v = {"mesh": MESH.format(p=n)}
        if k["parts"]:
            v["moving"] = {"anims": n, "parts": [{"part": f"{n}_{q}", "mesh": PART.format(p=n, q=q)} for q in k["parts"]],
                           "play": [{"clip": k["clips"][0], "when": "always", "loop": True}]}
        v["parts"] = [{"shape": "box", "size": [d["size"][0] * .8, d["size"][1] * .8, k["high"]], "color": [.16, .17, .18]}]
        v["sound"] = STEEL
        d["visual"] = v
        d["ours"] = [o for o in d.get("ours", []) if not o.startswith("visual")] + ["visual: our own model (tools/clusters)"]
        lines[i] = "  " + json.dumps(d) + ("," if line.rstrip().endswith(",") else "")
    with open(path, "w") as f:
        f.write("\n".join(lines))

    path = os.path.join(ROOT, "data", "defs", "Solids", "Solids.json")
    with open(path) as f:
        rows = [q.rstrip(",") for q in f.read().strip().strip("[]").strip("\n").split("\n") if q.strip()]
    rows = [q for q in rows if json.loads(q)["defName"] not in facts]
    for n, k in facts.items():
        hulls = [[c for x, y, z in h for c in (round(x, 2), round(-y, 2) + 0.0, round(z, 2))] for h in k["hulls"]]
        at = next((i for i, q in enumerate(rows) if json.loads(q)["defName"].lower() > n.lower()), len(rows))   # the rest keep their order
        rows.insert(at, "  " + json.dumps({"defName": n, "source": "mesh", "hulls": hulls}, separators=(",", ":")))
    with open(path, "w") as f:
        f.write("[\n" + ",\n".join(rows) + "\n]\n")

    path = os.path.join(ROOT, "assets", "codex_art.json")
    with open(path) as f:
        art = json.load(f)
    art["buildings"] = [b for b in art["buildings"] if b.get("def") not in facts]
    for n, k in facts.items():
        parts = [f"{n}_{q}" for q in k["parts"]]
        art["prep"][n] = {"kind": "building", "keepOrigin": True, "sharedSlots": "RC_Textures", **({"parts": parts, "animSubframes": 4} if parts else {})}
        folder = f"assets/raw/codex/{n}"
        b = {"name": n, "fbx": f"{folder}/{n}_Game.fbx", "combine": True, "slotTextureDir": "assets/raw/codex/RC_Textures",
             "sharedMaterialDir": "/Game/Rim3D/Generated/RemnantCluster/Materials", "normalOpenGL": True, "nanite": True}
        if parts:
            b["partFbx"] = [f"{folder}/{p}_Game.fbx" for p in parts]
            b["partBoxCollision"] = True
        art["buildings"].append({"def": n, "credit": "Claude (our own model; scanned surfaces from Poly Haven and ambientCG, CC0)", "art": b})
    with open(path, "w") as f:
        f.write(json.dumps(art, indent=1))


def main():
    tex, out = sys.argv[1:3]
    textures(tex, out)
    facts = {}
    for name in pieces.PIECES:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = RF.FPS
        p = pieces.make(name)
        facts[p.name] = export(p, out)
    wire(facts)
    print(len(facts), "pieces")


if __name__ == "__main__":
    main()
