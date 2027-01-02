"""Which hair styles grow_hair.py must grow again (grow_hair_cached.py; no Blender here, so the cloud tests run it).

Each style (with its Hat and Under versions, grown together) is stamped in <out>/grow_keys.json with a key of exactly
what it was grown from: the part of the body it was grown on (grow_hair.PARTS: a short cut never asks for skin below the
shoulders, and grow_hair.py stops a style that does and takes more of the body), the sizes measured on the body, for a
style that moves the shapes it collides with, the functions of ours that ran for it (shape_store.Watch: a change to the
braids leaves the bobs alone), the style's own settings, the hat, the still list, the seed and, for a MetaHuman
groom, its strands file and the MetaHuman head files. A style grows again when its key changed or any of its files or
grooms.json entries is missing; a style no longer listed is taken out (2026-12-22: one style or garment change made
every PR test regrow all ~260 grooms, 116 min).
"""
import hashlib
import json
import os

KEYS_FILE = "grow_keys.json"
# The art step before this one (tools/art_steps.json at 1acf629): its fingerprint in stamps.json says whether the
# grooms already in the folder were grown from today's inputs, so switching to per-style keys doesn't regrow them all.
LEGACY_STEP = {
    "run": [{"blender": ["-b", "-noaudio", "--python", "tools/makehuman/grow_hair.py", "--",
                         "game/Saved/MakeHuman/CreatorFemale/CreatorFemale.fbx", "game/Saved/Grooms/CreatorFemale"]},
            {"blender": ["-b", "-noaudio", "--python", "tools/makehuman/grow_hair.py", "--",
                         "game/Saved/MakeHuman/CreatorMale/CreatorMale.fbx", "game/Saved/Grooms/CreatorMale"]}],
    "inputs": ["tools/makehuman/grow_hair.py", "tools/makehuman/mh_hair_import.py", "tools/makehuman/hair_styles.json",
               "assets/hair_grooms.json", "assets/metahuman_hair.json"],
}
# grow_hair.py as it was then (this change only added --skip, which grows nothing differently).
LEGACY_BLOBS = {"tools/makehuman/grow_hair.py": "f5f62493b2f912426199f0fc4cb02292c2fd4190"}


def sha(*parts):
    h = hashlib.sha256()
    for p in parts:
        h.update(p if isinstance(p, bytes) else str(p).encode())
        h.update(b"\0")
    return h.hexdigest()


def file_sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def geometry_key(verts, tris, head, neck, arms, bone_of, eyes):
    """The body as grow_hair.py grows on it. Arrays rounded to 1 micrometre (the same FBX read twice gives the same key)."""
    import numpy as np

    def arr(x):
        return np.round(np.asarray(x, dtype=np.float64), 6).astype(np.float32).tobytes()

    eyes_txt = json.dumps(None if eyes is None else [[round(float(v), 6) for v in np.ravel(e)] for e in eyes])
    arms_txt = json.dumps({k: [round(float(v), 6) for v in np.ravel(p)] for k, p in sorted((arms or {}).items())})
    return sha(arr(verts), np.asarray(tris, dtype=np.int64).tobytes(), arr(head), arr(neck), arms_txt,
               json.dumps(list(bone_of) if bone_of is not None else None), eyes_txt)


def part_key(part, shapes):
    """One part of the body (grow_hair.Body.part) with what was measured on the whole of it. shapes: what the hair collides with."""
    import numpy as np

    def arr(x):
        return np.round(np.asarray(x, dtype=np.float64), 6).astype(np.float32).tobytes()
    sizes = [part.top, part.bottom, part.height, part.skull_r, part.shoulder_hair] + [part.heights[k] for k in sorted(part.heights)]
    own = sha(geometry_key(part.verts, part.tris, part.head, part.neck, part.arms, None, part.eyes), arr(part.skull), arr(sizes))
    return own, sha(own, *(json.dumps([s[0], s[1]]).encode() + arr(s[2]) + arr(s[3]) + arr([s[4]]) + arr(s[5]) for s in shapes))


# Keys as they were before 2027-01-02 (one text per style, made from the whole body and these two files as they then were,
# with either kind of line ending): hair with such a key is today's hair and stays.
OLD_CODE = [[("grow_hair.py", "967d52324edca546ba1011c94aaaa9cf8082c3d953574d3116e2ffff38e2647d"), ("mh_hair_import.py", "f86ac9589449e240a7b8ff72f7f29c5c3131fa0987324b3bed6a9b305dfbd41e")], [("grow_hair.py", "909951684558139ea81a898c50ca0e792a32efac8b36cd6aa5cd0dfc06b59af0"), ("mh_hair_import.py", "7af113d164fcca7d45b8a560ddabc0ebd968ff22f2c045d57e0bc00835ca6244")]]


def old_codes():
    return [sha(*(f"{name}:{s}" for name, s in files)) for files in OLD_CODE]


def jobs_of(name, style, hat, no_hats, still, undercoat):
    """The files a style makes, as grow_hair.main lists its jobs (the MetaHuman undercoat only when its base was imported)."""
    out = [name]
    if hat and not no_hats and not style.get("no_hat"):
        out.append(name + "Hat")
    if style.get("metahuman"):
        under = not (name in still or style.get("no_under"))
    else:
        under = undercoat(style) is not None
    if under:
        out.append(name + "Under")
    return out


def style_key(name, style, geometry, code, hat, no_hats, still, seed, count_scale, mh_files):
    """mh_files: {file name: sha} of the MetaHuman files this style reads (its .strands and the head files), or {}."""
    return sha(geometry, code, json.dumps(style, sort_keys=True), json.dumps(hat if hat and not no_hats else None,
               sort_keys=True), name in still, seed, count_scale, json.dumps(mh_files, sort_keys=True))


def stale(wanted, keys_now, keys_old, out_dir, manifest_styles, jobs):
    """The styles to grow again: key changed, or a file or grooms.json entry of any of its jobs missing."""
    out = []
    for name in wanted:
        if keys_old.get(name) != keys_now[name]:
            out.append(name)
            continue
        if any(j not in manifest_styles or not os.path.exists(os.path.join(out_dir, j + ".abc")) for j in jobs[name]):
            out.append(name)
    return out


def load_json(path, default):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


def legacy_fingerprint(git_blobs):
    """update.py's fingerprint of LEGACY_STEP, with today's blobs of its inputs (git_blobs: patterns -> {path: blob})."""
    blobs = dict(git_blobs(sorted(set(LEGACY_STEP["inputs"]))))
    blobs.update(LEGACY_BLOBS)
    h = hashlib.sha256()
    h.update(json.dumps(LEGACY_STEP["run"], sort_keys=True).encode())
    for path, blob in sorted(blobs.items()):
        h.update(f"{path} {blob}\n".encode())
    return h.hexdigest()


def may_adopt(out_dir, stamps_path, legacy_print, newer_inputs, before_steps=("creator-bodies", "metahuman-hair-export")):
    """True when the grooms already in out_dir (no grow_keys.json yet) were grown from today's inputs: the last
    successful hair-grow here had the old step's fingerprint for today's files, and the hair came after its inputs
    outside Git (the body FBX, the MetaHuman files). Either grooms.json is newer than every one of those files, or the
    stamps show hair-grow done after every step that makes them (before_steps). The stamps cover a body that came back
    from the art cache with its first build's file time while its hair did not: the hair's cache key holds the body's,
    so hair stamped after the body was grown on that same body. Anything less and every style grows again."""
    manifest = os.path.join(out_dir, "grooms.json")
    if os.path.exists(os.path.join(out_dir, KEYS_FILE)) or not os.path.exists(manifest):
        return False
    stamps = load_json(stamps_path, {})
    hair = stamps.get("hair-grow", {})
    if not hair.get("done") or hair["done"] != legacy_print:
        return False
    made = os.path.getmtime(manifest)
    if all(os.path.getmtime(p) <= made for p in newer_inputs if os.path.exists(p)):
        return True
    when = hair.get("when")
    befores = [stamps.get(n, {}) for n in before_steps]
    return bool(when) and all(b.get("done") and b.get("when") and b["when"] <= when for b in befores)


def prune(out_dir, manifest_path, wanted_jobs):
    """Styles no longer listed: their grooms.json entries and files go. Returns the names taken out."""
    manifest = load_json(manifest_path, None)
    if not manifest:
        return []
    gone = [k for k in manifest.get("styles", {}) if k not in wanted_jobs]
    for k in gone:
        entry = manifest["styles"].pop(k)
        f = os.path.join(out_dir, entry.get("file", k + ".abc"))
        if os.path.exists(f):
            os.remove(f)
    if gone:
        with open(manifest_path, "w") as f:
            json.dump(manifest, f, indent=1)
    return gone
