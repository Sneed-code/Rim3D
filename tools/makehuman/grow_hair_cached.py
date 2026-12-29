# Grows only the hair styles whose inputs changed (hair_keys.py), then grooms.json for all of them, with grow_hair.py.
#
#   blender.exe -b -noaudio --python tools/makehuman/grow_hair_cached.py -- <body.fbx> <out folder>
#
# The art step hair-grow runs this once per creator base. A style is grown again when anything it was grown from changed
# (its key in <out>/grow_keys.json) or one of its files is missing; the others keep their files and grooms.json entries.
# grooms.json itself (head, collision shapes, slider morphs) is always written again: it costs seconds and follows every
# body change. Keys are written only after grow_hair.py finished, so a run that stops midway grows the same styles again.
import json
import os
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools"))
import grow_hair  # noqa: E402
import hair_keys  # noqa: E402
import hair_own  # noqa: E402


def log(*a):
    print("[grow_hair_cached]", *a, flush=True)


def git_blobs(patterns):
    import subprocess
    out = subprocess.run(["git", "ls-files", "-s", "--"] + [f":(glob){p}" for p in patterns], cwd=REPO,
                         capture_output=True, text=True, check=False).stdout
    blobs = {}
    for line in out.splitlines():
        meta, _, path = line.partition("\t")
        parts = meta.split()
        if len(parts) >= 2:
            blobs[path] = parts[1]
    return blobs


def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("body")
    ap.add_argument("out")
    # Only for the cloud tests (a small body and style list); the art step passes none of these.
    ap.add_argument("--joints", default="")
    ap.add_argument("--config", default=os.path.join(HERE, "hair_styles.json"))
    ap.add_argument("--metahuman", default=os.path.join(REPO, "assets", "metahuman_hair.json"))
    ap.add_argument("--own", default=os.path.join(REPO, "assets", "hair_own.json"))
    ap.add_argument("--count-scale", type=float, default=1.0)
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:])
    body_path, out = os.path.abspath(a.body), os.path.abspath(a.out)
    joints = os.path.abspath(a.joints) if a.joints else ""
    seed, count_scale = 7, a.count_scale  # grow_hair.py's default seed
    config = json.load(open(a.config))
    styles = config["styles"]
    hat = config.get("hat")
    mh_config = hair_keys.load_json(a.metahuman, {})
    mh_dir = os.path.join(REPO, "game", "Saved", "MetaHumanHair")
    for name, entry in mh_config.get("styles", {}).items():
        if isinstance(entry, dict) and os.path.exists(os.path.join(mh_dir, entry["groom"] + ".strands")):
            styles[name] = dict(mh_config.get("defaults", {}), **entry, metahuman=entry["groom"])
    # Our own strand by strand styles (hair_own.py) go through grow_hair.py in a pass of their own.
    own_config = hair_keys.load_json(a.own, {}) if a.own else {}
    own_dir = os.path.join(REPO, "assets", "hair_own")
    own = {name: dict(own_config.get("defaults", {}), **entry, metahuman=name) for name, entry in own_config.get("styles", {}).items()}
    styles.update(own)
    still = set(hair_keys.load_json(os.path.join(REPO, "assets", "hair_grooms.json"), {}).get("still", []))
    wanted = list(styles)

    t0 = time.time()
    verts, tris, head, neck, keys, arms, bone_of = grow_hair.load_body(body_path, joints)
    geometry = hair_keys.geometry_key(verts, tris, head, neck, arms, bone_of, grow_hair.LAST_EYES)
    # Every module of ours grow_hair.py loaded (mh_hair_import.py, and any it imports later, such as a hair check).
    ours = sorted({os.path.abspath(m.__file__) for m in list(sys.modules.values())
                   if getattr(m, "__file__", None) and os.path.dirname(os.path.abspath(m.__file__)) == HERE}
                  - {os.path.abspath(__file__), os.path.join(HERE, "hair_keys.py"), os.path.join(HERE, "hair_own.py")})
    code = hair_keys.sha(*(os.path.basename(f) + ":" + hair_keys.file_sha(f) for f in ours))
    log("grown by", ", ".join(os.path.basename(f) for f in ours))
    mh_shared = {}
    if os.path.isdir(mh_dir):
        for f in sorted(os.listdir(mh_dir)):
            p = os.path.join(mh_dir, f)
            if os.path.isfile(p) and not f.endswith(".strands"):
                mh_shared[f] = hair_keys.file_sha(p)
    keys_now, jobs = {}, {}
    for name in wanted:
        st = styles[name]
        mh_files = {}
        if name in own:
            mh_files = {f: hair_keys.file_sha(os.path.join(own_dir, f)) for f in (name + ".strands.xz", "head_%s.json.xz" % st["head"])}
        elif st.get("metahuman"):
            mh_files = dict(mh_shared)
            mh_files[st["metahuman"] + ".strands"] = hair_keys.file_sha(os.path.join(mh_dir, st["metahuman"] + ".strands"))
        keys_now[name] = hair_keys.style_key(name, st, geometry, code, hat, False, still, seed, count_scale, mh_files)
        jobs[name] = hair_keys.jobs_of(name, st, hat, False, still, grow_hair.undercoat_style)

    keys_path = os.path.join(out, hair_keys.KEYS_FILE)
    manifest_path = os.path.join(out, "grooms.json")
    keys_old = hair_keys.load_json(keys_path, {})
    if not keys_old:
        newer = [body_path] + ([os.path.join(mh_dir, f) for f in os.listdir(mh_dir)] if os.path.isdir(mh_dir) else [])
        stamps = os.path.join(REPO, "game", "Saved", "ArtSteps", "stamps.json")
        if hair_keys.may_adopt(out, stamps, hair_keys.legacy_fingerprint(git_blobs), newer):
            keys_old = dict(keys_now)
            log("the grooms here were grown from today's inputs (last hair-grow): kept, keys written")
    manifest_styles = hair_keys.load_json(manifest_path, {}).get("styles", {})
    grow = hair_keys.stale(wanted, keys_now, keys_old, out, manifest_styles, jobs)
    keep = [n for n in wanted if n not in grow]
    log(f"{len(grow)} of {len(wanted)} styles to grow ({round(time.time() - t0, 1)} s to check):", ",".join(grow) or "none")

    more = ["--count-scale", str(count_scale)] + (["--joints", joints] if joints else [])
    sys.argv = [sys.argv[0], "--", body_path, out, "--skip", ",".join(keep), "--config", a.config,
                "--metahuman", a.metahuman] + more
    grow_hair.main()
    mine = [n for n in grow if n in own]
    if mine:
        with tempfile.TemporaryDirectory() as made:
            heads = {n: own[n]["head"] for n in mine}
            hair_own.unpack(own_dir, mine, heads, made)
            for sex in sorted(set(heads.values())):
                entries = {n: dict({k: v for k, v in own[n].items() if k not in ("head", "metahuman")}, groom=n) for n in mine if heads[n] == sex}
                listed = os.path.join(made, sex + ".json")
                with open(listed, "w") as f:
                    json.dump({"styles": entries}, f)
                sys.argv = [sys.argv[0], "--", body_path, out, "--styles", ",".join(entries), "--config", a.config, "--metahuman", listed,
                            "--metahuman-dir", os.path.join(made, sex)] + more
                grow_hair.main()
    gone = hair_keys.prune(out, manifest_path, {j for n in wanted for j in jobs[n]})
    if gone:
        log("taken out (no longer listed):", ",".join(gone))
    with open(keys_path, "w") as f:
        json.dump({n: keys_now[n] for n in wanted}, f, indent=1, sort_keys=True)
    log("done", out)


main()
