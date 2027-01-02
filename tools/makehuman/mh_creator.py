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
sys.path.insert(0, HERE)
import shape_store  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
BLENDER = os.environ.get("BLENDER") or (sorted(__import__("glob").glob(r"C:\Program Files\Blender Foundation\Blender 5.*\blender.exe")) or [r"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"])[-1]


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


def free_ram_gb():
    try:
        if os.name == "nt":
            import ctypes

            class Status(ctypes.Structure):
                _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
                    (n, ctypes.c_ulonglong) for n in ("total", "avail", "p1", "p2", "v1", "v2", "v3")]
            st = Status()
            st.length = ctypes.sizeof(Status)
            ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(st))
            return st.avail / 2 ** 30
        return os.sysconf("SC_AVPHYS_PAGES") * os.sysconf("SC_PAGE_SIZE") / 2 ** 30
    except (AttributeError, OSError, ValueError):
        return None


def worker_count(jobs, cores=None, free_gb=None, per_job_gb=3.0, reserve_gb=4.0):
    """How many Blender runs to do at once: a quarter of the cores (the build governor keeps most of the CPU free), as
    many as the free RAM holds beyond the reserve, never more than the jobs; RIM3D_BLENDER_WORKERS overrides."""
    forced = os.environ.get("RIM3D_BLENDER_WORKERS")
    if forced:
        return max(1, min(jobs, int(forced)))
    cores = cores or os.cpu_count() or 4
    free_gb = free_ram_gb() if free_gb is None else free_gb
    n = max(1, cores // 4)
    if free_gb is not None:
        n = min(n, int((free_gb - reserve_gb) // per_job_gb))
    return max(1, min(jobs, n))


def run_many(items, run=None):
    """items: [(cfg, work, label)]. Runs them side by side (worker_count) and fails if any failed."""
    run = run or globals()["run"]
    n = worker_count(len(items))
    if n <= 1:
        for it in items:
            run(*it)
        return
    print(f"  {len(items)} Blender runs, {n} at once")
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(n) as pool:
        for f in [pool.submit(run, *it) for it in items]:
            f.result()


def run(cfg, work, label):
    path = os.path.join(work, label + ".json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=1)
    started = time.time()
    script = [os.path.join(HERE, "mh_export.py"), "--", path]
    if cfg.get("dump_vertices"):     # one shape: with a record of what it was made from (shape_store.py)
        script = [os.path.join(HERE, "fit_trace.py"), "--", path, script[0], os.path.join(work, label + ".read.json")]
    result = subprocess.run([BLENDER, "-b", "-noaudio", "--python"] + script,
                            capture_output=True, text=True, encoding="utf-8", errors="replace")
    lines = [l for l in result.stdout.splitlines() if l.startswith("[mh_export]") and ("morph" in l or "done" in l or "vertices" in l)]
    print(f"  {label}: exit {result.returncode}, {time.time() - started:.0f} s", *(["\n    " + l for l in lines]))
    if result.returncode != 0:
        print(result.stdout[-3000:], result.stderr[-3000:])
        raise SystemExit(f"{label} failed")


def target_path(name):
    """A creator.json target name's file, for the face targets linear_morphs.py can use; None otherwise."""
    if name.startswith("{mhfaces}/"):
        return os.path.join(REPO, "assets", "mh_faceshapes", name.split("/", 1)[1] + ".target")
    if name.startswith("{mhrig}/"):
        return os.path.join(REPO, "assets", "mh_facerig", name.split("/", 1)[1] + ".target")
    if name.startswith("{people}/"):
        return os.path.join(REPO, "assets", "people_faces", name.split("/", 1)[1] + ".target.gz")
    if name.startswith("{uneven}/"):
        return os.path.join(REPO, "assets", "mh_uneven", name.split("/", 1)[1] + ".target.gz")
    if name.startswith("{faceunits}/") and os.environ.get("FACEUNITS_DIR"):
        import faceunits
        return faceunits.find(os.environ["FACEUNITS_DIR"], name.split("/", 1)[1])
    return None


def single_target(change):
    """(file, weight) when a morph is one face target file and nothing else, else None."""
    targets = change.get("targets") if isinstance(change, dict) else None
    if not targets or len(targets) != 1 or set(change) - {"targets", "linear"}:
        return None
    (name, weight), = targets.items()
    path = target_path(name)
    return (path, float(weight)) if path and os.path.exists(path) else None


def make_linear(base, linear, morphs, plain_npz):
    """The "linear" morphs (MetaHuman's face rig, sneed 2026-12-14): learnt from the face morphs just built in Blender and
    laid on in Python (linear_morphs.py), seconds instead of a Blender build each. If the learnt map does not check out,
    they are built in Blender after all."""
    sys.path.insert(0, HERE)
    import linear_morphs
    started = time.time()
    try:
        training = []
        for name, change in base["morphs"].items():
            one = single_target(change)
            # (Not from the real faces' ways: they move the whole head a little, and the map was checked without them.)
            if one and not name.startswith(("Real", "Uneven")) and not change.get("linear") and os.path.exists(morphs.get(name, "")):
                training.append((morphs[name], linear_morphs.read_target(one[0]) * one[1]))
        lmap = linear_morphs.LinearMap(log=lambda *a: print("  ", *a)).fit(plain_npz, training)
        for variant, _work, name in linear:
            path, weight = single_target(base["morphs"][name])
            lmap.apply(linear_morphs.read_target(path) * weight, variant["dump_vertices"])
        print(f"  {len(linear)} linear face morphs from {len(training)} built ones in {time.time() - started:.0f} s")
    except (ValueError, TypeError, OSError) as e:
        print(f"  linear face morphs did not check out ({e}): building all {len(linear)} in Blender")
        run_many(linear)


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
        # Each shape's points are kept (shape_store.py): only the shapes a change touches are built again.
        store = shape_store.Store("bodies", base["name"], BLENDER)
        # Grown pubic hair: one layout, chosen on the base, so every variant has the same hairs (a first pass makes it).
        if cfg.get("pubic_grow"):
            cfg["pubic_layout"] = os.path.join(work, "pubic_layout.json")
            first = dict(cfg, dump_vertices=os.path.join(work, "_layout.npz"), skin_normal=False)
            first["out"] = os.path.join(work, "_layout", "_layout.fbx")
            if not (reuse and os.path.exists(cfg["pubic_layout"])):
                shape_store.build(store, [(first, work, "_layout")], run, run_many, extra=cfg["pubic_layout"])
        morphs = {}
        sided = {}
        todo = []
        linear = []   # face morphs laid on by linear_morphs.py instead of a Blender build each
        for name, change in base["morphs"].items():
            # A one-sided morph ({"from": "<morph>", "side": "l" or "r"}) reuses another morph's build and keeps its change
            # on one side of the face (mh_common.add_morphs): left and right mouth units for facial capture.
            if "from" in change:
                sided[name] = change
                continue
            variant = merge(cfg, {k: v for k, v in change.items() if k not in ("corrective", "linear")})
            variant["out"] = os.path.join(work, name, name + ".fbx")   # its skin copies stay out of the way
            variant["dump_vertices"] = os.path.join(work, name + ".npz")
            variant["skin_normal"] = False
            if not (reuse and os.path.exists(variant["dump_vertices"])):
                (linear if change.get("linear") else todo).append((variant, work, name))
            morphs[name] = variant["dump_vertices"]
        shape_store.build(store, todo, run, run_many)
        # A corrective morph ({"corrective": [morph, ...], ...its change}) is built with all those morphs' changes at once
        # and keeps only what that build differs by from their sum, so worn together at full they give that build (sneed
        # 2026-12-03: the innie at the largest genital size pushed the inner lips back out, as the size morph pushes all
        # the vulva out along its normals; GenitalInnieLarge tucks them in again). Needs the plain base's vertices.
        correctives = {n: c["corrective"] for n, c in base["morphs"].items() if "corrective" in c}
        plain_npz = os.path.join(work, "_base.npz")
        if (correctives or linear or base.get("scalp_follow", True)) and not (reuse and os.path.exists(plain_npz)):
            plain = dict(cfg, dump_vertices=plain_npz, skin_normal=False)
            plain.pop("morphs", None)
            plain["out"] = os.path.join(work, "_base", "_base.fbx")
            shape_store.build(store, [(plain, work, "_base")], run, run_many)
        print(" ", store.said(), flush=True)
        if linear:
            make_linear(base, linear, morphs, plain_npz)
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
        # The animal kin (mh_kin.py, docs/design/kin.md): heads, hands, feet and their face units, where assets/raw/kin has them.
        if base.get("kin", True) and os.path.exists(plain_npz):
            sys.path.insert(0, HERE)
            import mh_kin
            morphs = mh_kin.add(plain_npz, morphs, base["name"], os.path.join(work, "_kin"), log=lambda *a: print("  ", *a))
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
        # Face shapes carry the teeth instead of stretching them (mh_mouth.carry_teeth, in the base's own build).
        singles = {name: single_target(change) for name, change in base["morphs"].items() if name.startswith("Face_")}
        cfg["face_targets"] = {name: [one[0], one[1]] for name, one in singles.items() if one}
        cfg["work"] = work
        # The MetaHuman head mesh body beside the base (mh_headtopo.py): its head prepared from the DNA file here (system
        # Python), welded on in the base's own Blender build.
        if base.get("mhHeadTopology"):
            sys.path.insert(0, HERE)
            import mh_headtopo
            cfg["mh_head_topology"] = mh_headtopo.ensure(base["mhHeadTopology"])
        run(cfg, work, base["name"])
        store.tidy()
        # The 4K skin beside it, for the creator's switch (skin_4k.py).
        folder = os.path.join(REPO, "game", "Saved", "MakeHuman", base["name"])
        subprocess.run([sys.executable, os.path.join(HERE, "skin_4k.py"), folder], check=False)


if __name__ == "__main__":
    main()
