# Builds the character creator's base bodies (docs/design/makehuman.md, "Character creator"): each base is one MakeHuman
# character exported with a morph per slider. A morph is the difference between the base and a variant build of it with
# one setting changed (a macro slider, detail targets, horns or tail shrunk away), so any mix of sliders is a blend of
# morphs on one skinned mesh in the game.
#   python tools/makehuman/mh_creator.py [tools/makehuman/creator.json] [base name ...]
import copy
import json
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
BLENDER = os.environ.get("BLENDER", r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe")


def merge(base, change):
    """The base config with a variant's changes: "macro" and "targets" are merged key by key, anything else replaced."""
    out = copy.deepcopy(base)
    for key, value in change.items():
        if key in ("macro", "targets") and isinstance(value, dict):
            out.setdefault(key, {})
            for k, v in value.items():
                if k == "race" and isinstance(v, dict):
                    out[key].setdefault("race", {}).update(v)
                else:
                    out[key][k] = v
        else:
            out[key] = copy.deepcopy(value)
    return out


def morph_file(value):
    return value["path"] if isinstance(value, dict) else value


def run(cfg, work, label):
    path = os.path.join(work, label + ".json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=1)
    started = time.time()
    result = subprocess.run([BLENDER, "-b", "-noaudio", "--python", os.path.join(HERE, "mh_export.py"), "--", path],
                            capture_output=True, text=True, encoding="utf-8", errors="replace")
    lines = [l for l in result.stdout.splitlines() if l.startswith("[mh_export]") and ("morph" in l or "done" in l or "vertices" in l)]
    print(f"  {label}: exit {result.returncode}, {time.time() - started:.0f} s", *(["\n    " + l for l in lines]))
    if result.returncode != 0:
        print(result.stdout[-3000:], result.stderr[-3000:])
        raise SystemExit(f"{label} failed")


def main():
    args = sys.argv[1:]
    config = args[0] if args and args[0].endswith(".json") else os.path.join(HERE, "creator.json")
    only = [a for a in args if not a.endswith(".json")]
    spec = json.load(open(config, encoding="utf-8"))
    # The ARKit face units (faceunits.py) are fetched once before any build that uses them.
    if "{faceunits}/" in json.dumps(spec):
        sys.path.insert(0, HERE)
        import faceunits
        os.environ["FACEUNITS_DIR"] = faceunits.ensure()
    for base in spec["bases"]:
        if only and base["name"] not in only:
            continue
        print("base", base["name"])
        # MH_CREATOR_REUSE=1: the newest earlier work folder's variant builds are kept (only the base is built again),
        # for trying out base-only steps such as the wrinkles.
        reuse = None
        if os.environ.get("MH_CREATOR_REUSE"):
            earlier = sorted((os.path.join(tempfile.gettempdir(), d) for d in os.listdir(tempfile.gettempdir()) if d.startswith("mh_creator_" + base["name"] + "_")),
                             key=os.path.getmtime)
            reuse = earlier[-1] if earlier else None
        work = reuse or tempfile.mkdtemp(prefix="mh_creator_" + base["name"] + "_")
        cfg = copy.deepcopy(base["config"])
        cfg["out"] = f"game/Saved/MakeHuman/{base['name']}/{base['name']}.fbx"
        # Grown pubic hair: one layout, chosen on the base, so every variant has the same hairs (a first pass makes it).
        if cfg.get("pubic_grow"):
            cfg["pubic_layout"] = os.path.join(work, "pubic_layout.json")
            first = dict(cfg, dump_vertices=os.path.join(work, "_layout.npz"), skin_normal=False)
            first["out"] = os.path.join(work, "_layout", "_layout.fbx")
            if not (reuse and os.path.exists(cfg["pubic_layout"])):
                run(first, work, "_layout")
        morphs = {}
        sided = {}
        for name, change in base["morphs"].items():
            # A one-sided morph ({"from": "<morph>", "side": "l" or "r"}) reuses another morph's build and keeps its change
            # on one side of the face (mh_common.add_morphs): left and right mouth units for facial capture.
            if "from" in change:
                sided[name] = change
                continue
            variant = merge(cfg, {k: v for k, v in change.items() if k != "corrective"})
            variant["out"] = os.path.join(work, name, name + ".fbx")   # its skin copies stay out of the way
            variant["dump_vertices"] = os.path.join(work, name + ".npz")
            variant["skin_normal"] = False
            if not (reuse and os.path.exists(variant["dump_vertices"])):
                run(variant, work, name)
            morphs[name] = variant["dump_vertices"]
        # A corrective morph ({"corrective": [morph, ...], ...its change}) is built with all those morphs' changes at once
        # and keeps only what that build differs by from their sum, so worn together at full they give that build (sneed
        # 2026-12-03: the innie at the largest genital size pushed the inner lips back out, as the size morph pushes all
        # the vulva out along its normals; GenitalInnieLarge tucks them in again). Needs the plain base's vertices.
        correctives = {n: c["corrective"] for n, c in base["morphs"].items() if "corrective" in c}
        plain_npz = os.path.join(work, "_base.npz")
        if (correctives or base.get("scalp_follow", True)) and not (reuse and os.path.exists(plain_npz)):
            plain = dict(cfg, dump_vertices=plain_npz, skin_normal=False)
            plain.pop("morphs", None)
            plain["out"] = os.path.join(work, "_base", "_base.fbx")
            run(plain, work, "_base")
        for name, parts in correctives.items():
            import numpy as np
            plain_data = np.load(plain_npz)
            built = dict(np.load(morphs[name]))
            sources = [np.load(morphs[p]) for p in parts]
            out_data = {}
            for mesh, together in built.items():
                if mesh not in plain_data.files or any(mesh not in d.files or len(d[mesh]) != len(together) for d in sources):
                    continue
                if len(plain_data[mesh]) != len(together):
                    continue
                # together - sum(part - plain) is the plain mesh plus only the correction (an absolute shape key).
                corrected = together.astype(np.float64)
                for d in sources:
                    corrected -= d[mesh].astype(np.float64) - plain_data[mesh]
                out_data[mesh] = corrected.astype(np.float32)
            path = os.path.join(work, name + "_corrective.npz")
            np.savez(path, **out_data)
            morphs[name] = path
            print("  corrective", name, "from", parts, "on", len(out_data), "meshes")
        # The scalp follows the hair (scalp_follow.py, sneed 2026-11-28): each morph's change on the hair-covered scalp
        # becomes the scale per axis and move the game moves the hair by, so no slider mix shows skin through the hair.
        if base.get("scalp_follow", True):
            sys.path.insert(0, HERE)
            import scalp_follow
            morphs = scalp_follow.follow_npz(plain_npz, morphs, os.path.join(work, "_scalp"),
                                             log=lambda *a: print("  ", *a))
        for name, change in sided.items():
            morphs[name] = {"path": morph_file(morphs[change["from"]]), "side": change["side"]}
        cfg["morphs"] = morphs
        run(cfg, work, base["name"])
        # The 4K skin beside it, for the creator's switch (skin_4k.py).
        folder = os.path.join(REPO, "game", "Saved", "MakeHuman", base["name"])
        subprocess.run([sys.executable, os.path.join(HERE, "skin_4k.py"), folder], check=False)


if __name__ == "__main__":
    main()
