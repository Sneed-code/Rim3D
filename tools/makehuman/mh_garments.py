# Fits every garment in assets/makehuman_garments.json, and every artificial limb in assets/makehuman_limbs.json (from the
# Codex folder; docs/design/artificial-limbs.md), to the character creator's bases and writes each as an FBX of its
# own, with the base's body-shape morphs (docs/design/clothes-draw.md "MakeHuman bodies"):
#   game/Saved/MakeHuman/<Base>/Garments/<Garment>/<Garment>.fbx (+ materials.json)
# Like mh_creator.py, a morph is the difference between the base and a variant build with one slider changed, but only
# the sliders that change the body's shape are built (face expressions, horns, tails and pubic hair do not move clothes).
# The bodies themselves are not exported again. Then: UnrealEditor-Cmd game\Rim3D.uproject -run=MakeHumanArt -Garments
# A base whose fit inputs are unchanged since its last fit is kept as it is (fit_keys.py; --all fits every base again).
#   python tools/makehuman/mh_garments.py [--all] [base name ...]
#   python tools/makehuman/mh_garments.py --cover-only [base name ...]   only the skin-under-clothes cover (cover.png and
#       cover.json), from one Blender run per base without the morph variants: for trying cover changes quickly
import copy
import json
import os
import shutil
import sys
import subprocess
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import fit_keys  # noqa: E402
import mh_kin  # noqa: E402
import shape_store  # noqa: E402
from mh_creator import BLENDER, merge, worker_count  # noqa: E402

# Creator morphs that do not change a garment's shape.
# (Real00 on: the ways real faces differ. They stop above the neck and move the scalp under a hat by a millimetre at most.)
SKIP_PREFIXES = ("Face_", "No", "Pubic", "Genital", "Real", "Uneven")
# A race's ears and its bare hands and feet (off under gloves and shoes): only its head (collars) and body reach the clothes.
SKIP_RACE = ("Ears", "Hands", "Feet")
# Settings that only matter for the body's own export (and cost time).
BODY_ONLY = ("pubic_grow", "pubic_layout", "wrinkles", "pigment_mask", "body_areas", "skin_normal_strength", "save_blend")


def garments_for(base, spec):
    out = []
    for g in spec["garments"]:
        if g.get("bases") and base not in g["bases"]:
            continue  # a women's or men's cut
        mhclo = g.get("mhclo")
        if isinstance(mhclo, dict):
            mhclo = mhclo.get(base)
        if mhclo:
            out.append({"name": g["name"], "mhclo": mhclo})
        elif g.get("rule"):
            # Made on the body by a rule of ours (the harpies' scraps: tools/harpy/scraps.py) instead of fitted to it.
            sheets = {k: os.path.join(REPO, v) for k, v in g.get("sheets", {}).items()}
            if all(os.path.isfile(f) for f in sheets.values()):
                out.append({"name": g["name"], "rule": os.path.join(REPO, g["rule"]), "sheets": sheets, **{k: g[k] for k in ("cover", "rough") if k in g}})
            else:
                print("garments: no sheets for", g["name"], sheets)
    return out


def limbs_config():
    """The artificial limbs to fit (assets/makehuman_limbs.json) from the Codex folder, and the reference they were made
    on (docs/design/artificial-limbs.md). Empty when the Codex folder isn't on this PC."""
    codex = os.environ.get("RIM3D_CODEX", os.path.expanduser(os.path.join("~", "OneDrive", "Documents", "ChatGPT", "Models", "Rim3D_Codex")))
    spec = json.load(open(os.path.join(REPO, "assets", "makehuman_limbs.json"), encoding="utf-8"))
    limbs, ref_glb = [], ""
    for limb in spec["limbs"]:
        # "path": a model of ours in this repo's own folders instead of the Codex one (the harpy's leg).
        folder = os.path.join(REPO, limb["path"]) if limb.get("path") else os.path.join(codex, limb["folder"])
        glb = os.path.join(folder, limb["folder"] + "_Worn.glb")
        if not os.path.isfile(glb):
            print("limbs: not made yet", glb)
            continue
        limbs.append({"name": "Limb_" + limb["def"], "glb": glb, "slot": limb["slot"]})
        if not ref_glb and os.path.isfile(os.path.join(folder, "limb_reference.glb")):
            ref_glb = os.path.join(folder, "limb_reference.glb")
    return {"limbs": limbs, "limb_ref_glb": ref_glb, "limb_ref_json": os.path.join(HERE, "limb_reference.json")} if limbs and ref_glb else {}


def run(cfg, work, label, script=None, skip=None):
    """One Blender build (mh_export.py, or script), through fit_trace.py: <work>/<label>.read.json lists the repo files
    it read."""
    path = os.path.join(work, label + ".json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=1)
    started = time.time()
    cmd = [BLENDER, "-b", "-noaudio", "--python", os.path.join(HERE, "fit_trace.py"), "--", path,
           script or os.path.join(HERE, "mh_export.py"), os.path.join(work, label + ".read.json")] + ([skip] if skip else [])
    result = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    lines = [l for l in result.stdout.splitlines() if l.startswith("[mh_export]") and ("morph" in l or "done" in l or "vertices" in l
                                                                                      or "stump" in l or "exported" in l)]
    print(f"  {label}: exit {result.returncode}, {time.time() - started:.0f} s", *(["\n    " + l for l in lines]), flush=True)
    if result.returncode != 0:
        print(result.stdout[-3000:], result.stderr[-3000:])
        raise SystemExit(f"{label} failed")


def run_many(items, run=None):
    """items: [(cfg, work, label[, script, skip])]. Runs them side by side (worker_count) and fails if any failed."""
    run = run or globals()["run"]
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


def read_by(work, labels):
    """Every repo file the runs read (their .read.json files), None if one is missing."""
    out = set()
    for label in labels:
        try:
            with open(os.path.join(work, label + ".read.json"), encoding="utf-8") as f:
                out.update(json.load(f))
        except (OSError, ValueError):
            return None
    return sorted(out)


def fit_settings(cfg, todo, extra_files=()):
    """The part of a base's build settings its fit is made from: no paths of this copy or its work folder."""
    here = ("out", "garments_out", "dump_vertices", "morphs", "limbs", "limb_ref_glb", "limb_ref_json")
    keep = {k: v for k, v in cfg.items() if k not in here}
    morphs = {label: {k: v for k, v in variant.items() if k not in here} for variant, _, label in todo}
    limbs = [{k: v for k, v in limb.items() if k != "glb"} for limb in cfg.get("limbs", [])]
    return {"cfg": keep, "morphs": morphs, "limbs": limbs,
            "files": fit_keys.file_stats([l["glb"] for l in cfg.get("limbs", [])]
                                         + ([cfg["limb_ref_glb"]] if cfg.get("limb_ref_glb") else []) + list(extra_files))}


def keep_or_fit(kind, name, folder, settings, fit, every=False):
    """Fits a base again (fit() returns the repo files its runs read) unless its key is unchanged and its files are all
    there; then writes its key. Returns True when it fitted."""
    keys_path = os.path.join(folder, fit_keys.KEYS_FILE[kind])
    keys = fit_keys.load_keys(keys_path)
    entry = keys.get(name)
    key, _ = fit_keys.base_key(kind, settings, entry.get("read") if entry else None)
    if not every and fit_keys.fresh(entry, key, folder):
        print(f"{kind} of {name}: unchanged since the last fit, kept", flush=True)
        return False
    files_now = fit_keys.outputs(kind, folder)
    if not every and not entry and files_now:
        stamps = os.path.join(REPO, "game", "Saved", "ArtSteps", "stamps.json")
        if fit_keys.may_adopt(kind, stamps, fit_keys.legacy_fingerprint(kind)):
            keys[name] = {"key": key, "read": None, "files": files_now}
            fit_keys.save_keys(keys_path, keys)
            print(f"{kind} of {name}: the fit here was made from today's inputs (last {fit_keys.STEP[kind]}): kept, "
                  "key written", flush=True)
            return False
    read = fit()
    key, _ = fit_keys.base_key(kind, settings, read)
    keys = fit_keys.load_keys(keys_path)
    keys[name] = {"key": key, "read": read, "files": fit_keys.outputs(kind, folder)}
    fit_keys.save_keys(keys_path, keys)
    return True


def main():
    cover_only = "--cover-only" in sys.argv[1:]
    every = "--all" in sys.argv[1:]
    only = [a for a in sys.argv[1:] if a not in ("--cover-only", "--all")]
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
        cfg["garments_out"] = os.path.join(REPO, "game", "Saved", "MakeHuman", name, "Garments")
        cfg["out"] = os.path.join(work, "_base", "_base.fbx")
        garments_dir = cfg["garments_out"]
        if cover_only:
            cfg["garments_out"] = os.path.join(work, "Garments")
        morphs = {}
        todo = []
        for morph, change in ({} if cover_only else base["morphs"]).items():
            if morph.startswith(SKIP_PREFIXES) or (morph.startswith("Race") and (morph.endswith(SKIP_RACE) or "Blink" in morph)):
                continue
            variant = merge(cfg, change)
            variant["out"] = os.path.join(work, morph, morph + ".fbx")
            variant["garments_out"] = os.path.join(work, morph, "Garments")  # parallel runs must not share files
            variant["dump_vertices"] = os.path.join(work, morph + ".npz")
            todo.append((variant, work, morph))
            morphs[morph] = variant["dump_vertices"]
        if cover_only:
            run_many(todo)
            cfg["morphs"] = morphs
            run(cfg, work, name)
            for f in ("cover.png", "cover.json"):
                shutil.copy2(os.path.join(cfg["garments_out"], f), os.path.join(garments_dir, f))
            print("cover of", name, "in", garments_dir)
            continue

        cfg["kin_files"] = mh_kin.files(name)
        if not cfg["kin_files"]:
            cfg.pop("kin_files")

        def fit(cfg=cfg, todo=todo, morphs=morphs, work=work, name=name):
            runs = list(todo)
            if cfg.get("kin_files"):
                plain = dict(cfg, dump_vertices=os.path.join(work, "_plain.npz"), out=os.path.join(work, "_plain", "_plain.fbx"),
                             garments_out=os.path.join(work, "_plain", "Garments"))
                runs.append((plain, work, "_plain"))
            store = shape_store.Store("garments", name, BLENDER)     # only the shapes a change touches are built again
            shape_store.build(store, [it + (None, cfg["garments_out"]) for it in runs], run, run_many)
            print(" ", store.said(), flush=True)
            if cfg.get("kin_files"):      # the animal kin's heads and chests (docs/design/kin.md)
                morphs = mh_kin.add_worn(os.path.join(work, "_plain.npz"), morphs, name, os.path.join(work, "_kin"))
            cfg["morphs"] = morphs
            run(cfg, work, name, None, cfg["garments_out"])
            store.tidy()
            print("garments of", name, "in", cfg["garments_out"], "morphs:", ", ".join(morphs))
            return read_by(work, [label for _, _, label in todo] + [name])

        os.makedirs(garments_dir, exist_ok=True)
        keep_or_fit("garments", name, garments_dir, fit_settings(cfg, todo), fit, every)
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
