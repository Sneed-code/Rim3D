# Which creator bases the garments-fit and stumps-fit art steps must fit again (mh_garments.py, mh_stumps_fit.py).
#
# Both steps rebuild every body-shape variant of a base (most of their time) whenever they run, and they run after every
# creator-bodies change, even one that never touches the clothes (a skin texture, the MetaHuman-layout bases). A base is
# now fitted again only when its key changes. The key holds everything the fit is made from:
#   - the base's settings as the step builds them (creator.json's config and body-shape morphs, the garment list, the
#     artificial limbs and their files' sizes and times),
#   - every file of this repo the step's Python read last time it ran (fit_trace.py records them: its modules and data),
#     plus the step's own scripts, by content.
# A base with no record yet keys on all of the Blender scripts' modules and the data the art steps list (bigger, so
# safer). A base is also fitted again when a file its last fit wrote is missing. The keys file of a step sits in the
# folder it writes (garments: Garments/fit_keys.json; stumps: Garments/Stump_keys.json, so the art cache keeps each with
# its own step's files) and is written only after a fit finished.
#
# The first run after this came in has no keys: the fits already there are kept (keys written, nothing fitted) when the
# step's last successful run had the fingerprint it had before this change, and it ran after the last creator-bodies
# (stamps.json), like grow_hair_cached.py does for hair.
import ast
import hashlib
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

KEYS_FILE = {"garments": "fit_keys.json", "stumps": "Stump_keys.json"}
STEP = {"garments": "garments-fit", "stumps": "stumps-fit"}
BLENDER_SCRIPTS = {"garments": ["tools/makehuman/mh_export.py"],
                   "stumps": ["tools/makehuman/mh_stumps_blender.py", "tools/makehuman/mh_export.py"]}
PARENT_SCRIPT = {"garments": "tools/makehuman/mh_garments.py", "stumps": "tools/makehuman/mh_stumps_fit.py"}
# The steps' fingerprints before fit keys (2026-12-22): these inputs were added, these scripts changed.
NEW_INPUTS = {"garments": ["tools/makehuman/fit_keys.py", "tools/makehuman/fit_trace.py"],
              "stumps": ["tools/makehuman/fit_keys.py", "tools/makehuman/fit_trace.py", "tools/makehuman/mh_garments.py"]}
LEGACY_BLOBS = {"tools/makehuman/mh_garments.py": "e4ea32a79bdb0160be7c7cc77261e8b8faa8ba78",
                "tools/makehuman/mh_stumps_fit.py": "a9f06e8f2a26a28e761ceca6db80cc651f5c5e36"}


def file_sha(path):
    h = hashlib.sha256()
    try:
        with open(path, "rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
    except OSError:
        return "missing"
    return h.hexdigest()


def closure(scripts, root=REPO):
    """Repo-relative paths of the scripts and every module of tools/makehuman they import, at any depth, also imports
    inside functions (more than a run loads: safe)."""
    folder = os.path.join(root, "tools", "makehuman")
    seen, todo = set(), list(scripts)
    while todo:
        rel = todo.pop()
        if rel in seen:
            continue
        path = os.path.join(root, rel)
        if not os.path.isfile(path):
            continue
        seen.add(rel)
        try:
            tree = ast.parse(open(path, encoding="utf-8").read())
        except (OSError, SyntaxError, ValueError):
            continue
        for node in ast.walk(tree):
            names = []
            if isinstance(node, ast.Import):
                names = [a.name for a in node.names]
            elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                names = [node.module]
            for n in names:
                top = n.split(".")[0]
                if os.path.isfile(os.path.join(folder, top + ".py")):
                    todo.append(f"tools/makehuman/{top}.py")
    return sorted(seen)


def listed_data(kind, root=REPO):
    """The data files (not Python) the art steps list for this step and for creator-bodies, except creator.json (its
    part for the base is in the key itself)."""
    import glob
    steps = json.load(open(os.path.join(root, "tools", "art_steps.json"), encoding="utf-8"))["steps"]
    out = set()
    for s in steps:
        if s["name"] in ("creator-bodies", STEP[kind]):
            for pattern in s.get("inputs", []):
                if pattern.endswith(".py") or pattern.endswith("creator.json"):
                    continue
                out.update(os.path.relpath(p, root).replace("\\", "/") for p in glob.glob(os.path.join(root, pattern)))
    return sorted(out)


def base_key(kind, settings, read, root=REPO):
    """settings: the base's fit settings (JSON-able, no paths of this copy). read: repo-relative files the fit reads
    (None: not recorded yet). Returns (key, the file list it used)."""
    files = sorted(set(read if read is not None else closure(BLENDER_SCRIPTS[kind], root) + listed_data(kind, root))
                   | set(closure([PARENT_SCRIPT[kind]], root)) | {"tools/makehuman/fit_trace.py"})
    h = hashlib.sha256(json.dumps({"kind": kind, "settings": settings}, sort_keys=True, default=str).encode())
    for rel in files:
        h.update(f"{rel} {file_sha(os.path.join(root, rel))}\n".encode())
    return h.hexdigest(), files


def file_stats(paths):
    """{path: [size, mtime]} of files outside the repo a fit reads (the artificial limbs' models)."""
    out = {}
    for p in paths:
        try:
            st = os.stat(p)
            out[p] = [st.st_size, int(st.st_mtime)]
        except OSError:
            out[p] = None
    return out


def load_keys(path):
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def save_keys(path, keys):
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(keys, f, indent=1, sort_keys=True)
    os.replace(tmp, path)


def outputs(kind, folder):
    """The files this step has in a base's Garments folder (repo-independent: relative to the folder)."""
    out = []
    for dirpath, _, files in os.walk(folder):
        rel_dir = os.path.relpath(dirpath, folder).replace("\\", "/")
        top = rel_dir.split("/")[0]
        for f in files:
            rel = f if rel_dir == "." else f"{rel_dir}/{f}"
            if f in KEYS_FILE.values() or f.endswith(".tmp"):
                continue
            is_stump = top.startswith("Stump_") or (rel_dir == "." and f.startswith("Stump_"))
            if is_stump == (kind == "stumps"):
                out.append(rel)
    return sorted(out)


def fresh(entry, key, folder):
    """True when the base's last fit had this key and every file it wrote is still there."""
    return bool(entry) and entry.get("key") == key and bool(entry.get("files")) and all(
        os.path.isfile(os.path.join(folder, f)) for f in entry["files"])


def legacy_fingerprint(kind, root=REPO):
    """update.py's fingerprint of the step as it was before fit keys, with today's files."""
    import sys
    sys.path.insert(0, os.path.join(root, "tools"))
    import update
    from pathlib import Path
    step = next(s for s in update.load_steps(Path(root) / "tools" / "art_steps.json") if s["name"] == STEP[kind])
    old = dict(step, inputs=[i for i in step.get("inputs", []) if i not in NEW_INPUTS[kind]])
    return update.fingerprint(old, Path(root), blobs=LEGACY_BLOBS)


def may_adopt(kind, stamps_path, legacy_print):
    """The fits already here were made from today's inputs: the step's last successful run had its old fingerprint for
    today's files, and it was stamped after creator-bodies (which it always ran after)."""
    stamps = load_keys(stamps_path)
    mine, body = stamps.get(STEP[kind], {}), stamps.get("creator-bodies", {})
    return (bool(mine.get("done")) and mine["done"] == legacy_print and bool(mine.get("when"))
            and bool(body.get("when")) and body["when"] <= mine["when"])
