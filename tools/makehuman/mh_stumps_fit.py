# The stump ends for the game's cuts on the character creator's bases (art step stumps-fit; mh_stumps.py, sneed
# 2026-12-09), written beside the clothes as garments with the base's body-shape morphs:
#   game/Saved/MakeHuman/<Base>/Garments/Stump_<Cut>_<L|R>/Stump_<Cut>_<L|R>.fbx (+ materials.json)
# Like mh_garments.py (a morph is the difference between the base and a variant build with one body-shape slider
# changed), but each Blender run only builds the body and its stump ends (mh_stumps_blender.py around mh_export.py): no
# clothes, no limbs, and the clothes' cover is left alone, so changing the stumps never fits every garment again.
# Then: UnrealEditor-Cmd game\Rim3D.uproject -run=MakeHumanArt -Garments
#   python tools/makehuman/mh_stumps_fit.py [base name ...]
import copy
import json
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
from mh_creator import BLENDER, merge, worker_count  # noqa: E402
from mh_garments import BODY_ONLY, SKIP_PREFIXES  # noqa: E402


def run(cfg, work, label):
    path = os.path.join(work, label + ".json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=1)
    started = time.time()
    result = subprocess.run([BLENDER, "-b", "-noaudio", "--python", os.path.join(HERE, "mh_stumps_blender.py"), "--", path],
                            capture_output=True, text=True, encoding="utf-8", errors="replace")
    lines = [l for l in result.stdout.splitlines() if l.startswith("[mh_export]") and ("stump" in l or "done" in l or "exported" in l)]
    print(f"  {label}: exit {result.returncode}, {time.time() - started:.0f} s", *(["\n    " + l for l in lines]), flush=True)
    if result.returncode != 0:
        print(result.stdout[-3000:], result.stderr[-3000:])
        raise SystemExit(f"{label} failed")


def run_many(items):
    n = worker_count(len(items))
    print(f"  {len(items)} Blender runs, {n} at once", flush=True)
    if n <= 1:
        for it in items:
            run(*it)
        return
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(n) as pool:
        for f in [pool.submit(run, *it) for it in items]:
            f.result()


def main():
    only = sys.argv[1:]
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
        run_many(todo)
        cfg["morphs"] = morphs
        run(cfg, work, name)
        print("stump ends of", name, "in", cfg["garments_out"], flush=True)


if __name__ == "__main__":
    main()
