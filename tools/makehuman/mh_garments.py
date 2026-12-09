# Fits every garment in assets/makehuman_garments.json, every artificial limb in assets/makehuman_limbs.json (from the
# Codex folder; docs/design/artificial-limbs.md) and the stump ends for the game's cuts (mh_stumps.py), to the character
# creator's bases and writes each as an FBX of its
# own, with the base's body-shape morphs (docs/design/clothes-draw.md "MakeHuman bodies"):
#   game/Saved/MakeHuman/<Base>/Garments/<Garment>/<Garment>.fbx (+ materials.json)
# Like mh_creator.py, a morph is the difference between the base and a variant build with one slider changed, but only
# the sliders that change the body's shape are built (face expressions, horns, tails and pubic hair do not move clothes).
# The bodies themselves are not exported again. Then: UnrealEditor-Cmd game\Rim3D.uproject -run=MakeHumanArt -Garments
#   python tools/makehuman/mh_garments.py [base name ...]
#   python tools/makehuman/mh_garments.py --cover-only [base name ...]   only the skin-under-clothes cover (cover.png and
#       cover.json), from one Blender run per base without the morph variants: for trying cover changes quickly
import copy
import json
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
from mh_creator import merge, run, run_many  # noqa: E402

# Creator morphs that do not change a garment's shape.
SKIP_PREFIXES = ("Face_", "No", "Pubic", "Genital")
# Settings that only matter for the body's own export (and cost time).
BODY_ONLY = ("pubic_grow", "pubic_layout", "wrinkles", "pigment_mask", "body_areas", "skin_normal_strength", "save_blend")


def garments_for(base, spec):
    out = []
    for g in spec["garments"]:
        if g.get("bases") and base not in g["bases"]:
            continue  # a women's or men's cut
        mhclo = g["mhclo"]
        if isinstance(mhclo, dict):
            mhclo = mhclo.get(base)
        if mhclo:
            out.append({"name": g["name"], "mhclo": mhclo})
    return out


def limbs_config():
    """The artificial limbs to fit (assets/makehuman_limbs.json) from the Codex folder, and the reference they were made
    on (docs/design/artificial-limbs.md). Empty when the Codex folder isn't on this PC."""
    codex = os.environ.get("RIM3D_CODEX", os.path.expanduser(os.path.join("~", "OneDrive", "Documents", "ChatGPT", "Models", "Rim3D_Codex")))
    spec = json.load(open(os.path.join(REPO, "assets", "makehuman_limbs.json"), encoding="utf-8"))
    limbs, ref_glb = [], ""
    for limb in spec["limbs"]:
        folder = os.path.join(codex, limb["folder"])
        glb = os.path.join(folder, limb["folder"] + "_Worn.glb")
        if not os.path.isfile(glb):
            print("limbs: not made yet", glb)
            continue
        limbs.append({"name": "Limb_" + limb["def"], "glb": glb, "slot": limb["slot"]})
        if not ref_glb and os.path.isfile(os.path.join(folder, "limb_reference.glb")):
            ref_glb = os.path.join(folder, "limb_reference.glb")
    return {"limbs": limbs, "limb_ref_glb": ref_glb, "limb_ref_json": os.path.join(HERE, "limb_reference.json")} if limbs and ref_glb else {}


def main():
    cover_only = "--cover-only" in sys.argv[1:]
    only = [a for a in sys.argv[1:] if a != "--cover-only"]
    creator = json.load(open(os.path.join(HERE, "creator.json"), encoding="utf-8"))
    spec = json.load(open(os.path.join(REPO, "assets", "makehuman_garments.json"), encoding="utf-8"))
    for base in creator["bases"]:
        name = base["name"]
        if (only and name not in only) or name not in spec.get("bases", []):
            continue
        garments = garments_for(name, spec)
        print("base", name, len(garments), "garments")
        work = tempfile.mkdtemp(prefix="mh_garments_" + name + "_")
        cfg = copy.deepcopy(base["config"])
        for key in BODY_ONLY:
            cfg.pop(key, None)
        cfg["skin_normal"] = False
        cfg["garments"] = garments
        cfg["garments_only"] = True
        cfg.update(limbs_config())
        cfg["stumps"] = True  # the stump ends for the game's cuts (mh_stumps.py)
        cfg["garments_out"] = os.path.join(REPO, "game", "Saved", "MakeHuman", name, "Garments")
        cfg["out"] = os.path.join(work, "_base", "_base.fbx")
        garments_dir = cfg["garments_out"]
        if cover_only:
            cfg["garments_out"] = os.path.join(work, "Garments")
        morphs = {}
        todo = []
        for morph, change in ({} if cover_only else base["morphs"]).items():
            if morph.startswith(SKIP_PREFIXES):
                continue
            variant = merge(cfg, change)
            variant["out"] = os.path.join(work, morph, morph + ".fbx")
            variant["garments_out"] = os.path.join(work, morph, "Garments")  # parallel runs must not share files
            variant["dump_vertices"] = os.path.join(work, morph + ".npz")
            todo.append((variant, work, morph))
            morphs[morph] = variant["dump_vertices"]
        run_many(todo)
        cfg["morphs"] = morphs
        run(cfg, work, name)
        if cover_only:
            for f in ("cover.png", "cover.json"):
                shutil.copy2(os.path.join(cfg["garments_out"], f), os.path.join(garments_dir, f))
            print("cover of", name, "in", garments_dir)
            continue
        print("garments of", name, "in", cfg["garments_out"], "morphs:", ", ".join(morphs))


if __name__ == "__main__":
    main()
