# The stump ends for the game's cuts on the character creator's bases (art step stumps-fit; mh_stumps.py, sneed
# 2026-12-09), written beside the clothes as garments with the base's body-shape morphs:
#   game/Saved/MakeHuman/<Base>/Garments/Stump_<Cut>_<L|R>/Stump_<Cut>_<L|R>.fbx (+ materials.json)
# Like mh_garments.py (a morph is the difference between the base and a variant build with one body-shape slider
# changed), but each Blender run only builds the body and its stump ends (mh_stumps_blender.py around mh_export.py): no
# clothes, no limbs, and the clothes' cover is left alone, so changing the stumps never fits every garment again.
# Then: UnrealEditor-Cmd game\Rim3D.uproject -run=MakeHumanArt -Garments
# A base whose stump inputs are unchanged since its last fit is kept as it is (fit_keys.py; --all fits every base again).
#   python tools/makehuman/mh_stumps_fit.py [--all] [base name ...]
import copy
import json
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import mh_kin  # noqa: E402
import shape_store  # noqa: E402
from mh_creator import BLENDER, merge  # noqa: E402
from mh_garments import BODY_ONLY, SKIP_PREFIXES, fit_settings, keep_or_fit, read_by, run, run_many  # noqa: E402

STUMPS_BLENDER = os.path.join(HERE, "mh_stumps_blender.py")


def main():
    every = "--all" in sys.argv[1:]
    only = [a for a in sys.argv[1:] if a != "--all"]
    creator = json.load(open(os.path.join(HERE, "creator.json"), encoding="utf-8"))
    spec = json.load(open(os.path.join(REPO, "assets", "makehuman_garments.json"), encoding="utf-8"))
    for base in creator["bases"]:
        name = base["name"]
        if (only and name not in only) or name not in spec.get("bases", []):
            continue  # (the bases that wear the clothes are the ones the game draws as MakeHuman people)
        print("base", name, "stump ends", flush=True)
        work = tempfile.mkdtemp(prefix="mh_stumps_" + name + "_")
        cfg = copy.deepcopy(base["config"])
        for key in BODY_ONLY:
            cfg.pop(key, None)
        cfg["skin_normal"] = False
        cfg["garments"] = []
        cfg["garments_only"] = True
        cfg["garments_out"] = os.path.join(REPO, "game", "Saved", "MakeHuman", name, "Garments")
        cfg["out"] = os.path.join(work, "_base", "_base.fbx")
        morphs = {}
        todo = []
        for morph, change in base["morphs"].items():
            if morph.startswith(SKIP_PREFIXES):
                continue
            variant = merge(cfg, change)
            variant["out"] = os.path.join(work, morph, morph + ".fbx")
            variant["garments_out"] = os.path.join(work, morph, "Garments")
            variant["dump_vertices"] = os.path.join(work, morph + ".npz")
            todo.append((variant, work, morph))
            morphs[morph] = variant["dump_vertices"]
        garments_dir = cfg["garments_out"]
        cfg["kin_files"] = mh_kin.files(name)
        if not cfg["kin_files"]:
            cfg.pop("kin_files")

        def fit(cfg=cfg, todo=todo, morphs=morphs, work=work, name=name):
            runs = list(todo)
            if cfg.get("kin_files"):      # as mh_garments.py: the ends take the animal kin's necks and chests too (docs/design/kin.md)
                plain = dict(cfg, dump_vertices=os.path.join(work, "_plain.npz"), out=os.path.join(work, "_plain", "_plain.fbx"),
                             garments_out=os.path.join(work, "_plain", "Garments"))
                runs.append((plain, work, "_plain"))
            store = shape_store.Store("stumps", name, BLENDER)     # only the shapes a change touches are built again
            shape_store.build(store, [it + (STUMPS_BLENDER, garments_dir) for it in runs], run, run_many)
            print(" ", store.said(), flush=True)
            if cfg.get("kin_files"):
                morphs = mh_kin.add_worn(os.path.join(work, "_plain.npz"), morphs, name, os.path.join(work, "_kin"))
            cfg["morphs"] = morphs
            run(cfg, work, name, STUMPS_BLENDER, garments_dir)
            store.tidy()
            print("stump ends of", name, "in", cfg["garments_out"], flush=True)
            return read_by(work, [label for _, _, label in todo] + [name])

        os.makedirs(garments_dir, exist_ok=True)
        keep_or_fit("stumps", name, garments_dir, fit_settings(cfg, todo), fit, every)
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
