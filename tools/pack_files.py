"""Are all the files a branch's art steps read on this PC? Run it BEFORE the branch goes in the test line.

  python tools/pack_files.py --ref origin/<branch> [--sums <list>=<folder> ...]

It reads the branch out of Git (nothing is checked out, copied or changed) and looks for
- the source model or effect pictures of every entry in assets/codex_art.json in Rim3D_Codex,
- the surface pictures of every kit whose models only name their materials,
- every raw folder an art step reads, and every file under assets/raw that a step's own JSON list names,
- every file in the branch's own list, assets/pc_files.txt (size, place, pack), and of the city district's list, by size, and
- with --sums, every file of a pack's `sha256  ./path` list, compared by content, under that folder.

MISSING: put it there first; the exit code is 1. "made by" is a model that an art step's own script names, so that step should put it there.
"""

import argparse
import hashlib
import io
import json
import re
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import update  # noqa: E402


def git(root, *args):
    return subprocess.run(["git", "-C", str(root), *args], capture_output=True, text=True, encoding="utf-8",
                          errors="replace")


def show(root, ref, path):
    r = git(root, "show", f"{ref}:{path}")
    if r.returncode != 0:
        raise SystemExit(f"{ref} has no {path}: {r.stderr.strip()}")
    return r.stdout


def scriptWords(root, ref, steps):
    """{script that puts models in Rim3D_Codex: the names in it}: those the art steps run with that folder."""
    writers = {w for s in steps for c in s.get("run", []) for args in c.values() if isinstance(args, list) and "{codex}" in args
               for w in args if w.endswith(".py")} - {"tools/codex_prep.py"}
    r = subprocess.run(["git", "-C", str(root), "archive", ref, "tools"], capture_output=True)
    if r.returncode != 0:
        raise SystemExit(f"can't read the scripts of {ref}")
    out = {}
    with tarfile.open(fileobj=io.BytesIO(r.stdout)) as t:
        for m in t:
            if m.name in writers:
                out.setdefault(m.name, set()).update(re.findall(r"\w+", t.extractfile(m).read().decode("utf-8", errors="replace")))
            for w in writers:  # the names a script reads from its own lists: <its folder>/pieces/*.json
                if m.name.startswith(w.rsplit("/", 1)[0] + "/pieces/") and m.name.endswith(".json"):
                    out.setdefault(w, set()).update(re.findall(r"\w+", t.extractfile(m).read().decode("utf-8", errors="replace")))
    return out


def models(prep, codex, text=""):
    """[(entry, what is missing)] of codex_art.json's table, by the same rules as tools/codex_prep.py. A model whose finished
    game mesh is on assets/pc_files.txt (`text`) came without a source model: codex_prep.py goes on, listed() looks for it."""
    out = []
    for name, entry in sorted(prep.items()):
        if f"\tassets/raw/codex/{name}/{name}_Game.fbx\t" in text:
            continue
        folder = codex / (name if entry.get("kind") == "fx" else entry.get("from", name))
        if entry.get("kind") == "fx":
            if not any(folder.glob("*_Flipbook.png")):
                out.append((name, f"{folder.name}/*_Flipbook.png"))
        elif not (folder / f"{folder.name}.glb").is_file() and not (entry.get("file") and (folder / entry["file"]).is_file()):
            out.append((name, f"{folder.name}/{folder.name}.glb"))
        elif entry.get("file") and not (folder / entry["file"]).is_file():
            out.append((name, f"{folder.name}/{entry['file']} (the old one would be used)"))
    return out


PRESETS = "tools/presets/install_pieces.py"


def presets(what, codex, words):
    """[script] when a missing model is a piece of the pre-made buildings: that script copies <codex>/_presets/<batch>/pieces/<name>.glb into
    place and has no list of names (2026-12-31: 244 pieces were called missing in the frontier pack, and all of them lay there)."""
    name = what.split("/")[0]
    return [PRESETS] if PRESETS in words and any((codex / "_presets").glob(f"*/pieces/{name}.glb")) else []


def bareMaterial(m):
    """Only a name: no colour but the exporter's plain grey (0.8), no glow, nothing special."""
    colour = m.get("pbrMetallicRoughness", {}).get("baseColorFactor", [0.8, 0.8, 0.8, 1])
    return not m.get("extensions") and not any(m.get("emissiveFactor", [])) and all(abs(c - 0.8) < 0.01 for c in colour[:3])


def slotName(m):
    return re.sub(r"\.\d+$", "", m.get("name", ""))


def bareSheets(prep, codex):
    """[(entry, picture)] of kits with "sharedSlots" whose models carry only the NAMES of their materials: the pictures lie in a folder
    of their own beside the models, and without it every piece is plain grey. PR 730's towns were (12-25); no smoke notices a look.
    A picture inside a model that comes earlier on the list serves the later ones; one that comes later is too late, because
    tools/codex_prep.py has written the grey stand-in by then and keeps the first it writes (that was the towns' fault)."""
    out, seen = [], set()
    for name, entry in prep.items():
        shared = entry.get("sharedSlots")
        if not shared:
            continue
        folder = codex / entry.get("from", name)
        glb = folder / entry.get("file", f"{folder.name}.glb")
        if not glb.is_file():
            continue  # models() names it
        with open(glb, "rb") as f:
            head = f.read(20)
            if head[:4] != b"glTF":
                continue
            doc = json.loads(f.read(int.from_bytes(head[12:16], "little")))
        # In the model's own order. A material with a colour, a glow or glass of its own is meant to have no picture.
        for m in doc.get("materials", []):
            picture = f"{shared}/T_{slotName(m)}_BaseColor.png"
            if "baseColorTexture" in m.get("pbrMetallicRoughness", {}):
                seen.add(picture)
            elif bareMaterial(m) and not entry.get("seeThrough") and slotName(m) != "RimLamp" and picture not in seen and not (codex / picture).is_file():
                seen.add(picture)
                out.append((name, picture))
    return out


def rawFolders(steps, root, codex):
    """[(step, folder)] read but not there, leaving out what another step makes (a model's game files, exports)."""
    made = [m.replace("\\", "/").rstrip("/") for s in steps for m in s.get("makes", []) + s.get("cacheDirs", [])]
    out = []
    for step in steps:
        given = [w.split("=", 1)[-1] for c in step.get("run", []) for args in c.values() if isinstance(args, list) for w in args]
        reads = step.get("raw", []) + [w for w in given if w.startswith(("{codex}/", "assets/raw/")) and "." not in w]
        for rel in dict.fromkeys(reads):
            if rel.startswith(("assets/raw/codex", "game/")):
                continue  # made by the steps before it, or part of the game folder's own Content
            if any(m == rel or m.startswith(rel + "/") or rel.startswith(m + "/") for m in made):
                continue
            place = codex / rel[len("{codex}"):].strip("/") if rel.startswith("{codex}") else root / rel
            if not place.exists() or (place.is_dir() and not any(place.iterdir())):
                out.append((step["name"], rel))
    return out


def namedFiles(steps, root, read):
    """[(step, file)] a step's own JSON lists name under assets/raw that isn't there and no step makes. A look at the folders wasn't
    enough: the dogs' movements lay in a zip only pet_rigs.json names, and PR 730's test found out (12-25). `read` gives a file's text."""
    made = [m.replace("\\", "/").rstrip("/") for s in steps for m in s.get("makes", [])]
    out = []
    for step in steps:
        for path in step.get("inputs", []):
            text = read(path) if path.endswith(".json") else ""
            for rel in dict.fromkeys(re.findall(r'"(assets/raw/[^"!*{]+\.\w{2,5})(?=["!])', text or "")):
                if rel.startswith("assets/raw/codex") or any(rel == m or rel.startswith(m + "/") or m.startswith(rel.rsplit("/", 1)[0] + "/") for m in made):
                    continue
                if not (root / rel).is_file() and (step["name"], rel) not in out:
                    out.append((step["name"], rel))
    return out


def listed(text, codex, roots):
    """[(path, why, pack)] of assets/pc_files.txt: `bytes<TAB>place<TAB>pack`. Bytes "-" is any size, * in a place is anything. Clips
    in game/Saved count in any of `roots` (the line copies them from the game folder), the rest only in the first."""
    out = []
    for line in text.splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        size, rel, pack = (line.split("\t") + ["", ""])[:3]
        inCodex = rel.startswith("{codex}/")
        places = [codex] if inCodex else roots if rel.startswith("game/Saved/") else roots[:1]
        rest = rel[len("{codex}/"):] if inCodex else rel
        files = [f for p in places for f in (Path(p).glob(rest) if "*" in rest else [Path(p) / rest]) if f.is_file()]
        if not files:
            out.append((rel, "not there", pack))
        elif size != "-" and all(f.stat().st_size != int(size) for f in files):
            out.append((rel, f"another version ({files[0].stat().st_size} bytes, not {size})", pack))
    return out


def district(text):
    """The city district's own list (data/city/district_files.json) in the same form."""
    return "".join(f"{v[0]}\t{{codex}}/CityDistrict/{k}\tcity district pack\n" for k, v in json.loads(text)["files"].items())


def sums(listing, folder):
    """[(path, why)] of a pack's list that isn't there or isn't the same file."""
    out = []
    for line in Path(listing).read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        want, rel = line.split(None, 1)
        f = Path(folder) / rel.strip().lstrip("*")
        if not f.is_file():
            out.append((rel, "not there"))
            continue
        h = hashlib.sha256()
        with open(f, "rb") as fh:
            for block in iter(lambda: fh.read(1 << 20), b""):
                h.update(block)
        if h.hexdigest() != want:
            out.append((rel, "another version"))
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--ref", required=True)
    ap.add_argument("--root", default=str(update.ROOT), help="the folder whose assets/raw the test reads")
    ap.add_argument("--git", help="the clone that holds --ref (default: --root)")
    ap.add_argument("--play", help="the game folder, where the motion capture clips lie (default: --root)")
    ap.add_argument("--codex", default=update.PLACES["codex"])
    ap.add_argument("--all", action="store_true", help="name every file, not the first 40 and their packs")
    ap.add_argument("--sums", action="append", default=[], metavar="LIST=FOLDER")
    a = ap.parse_args(argv)
    root, codex, missing = Path(a.root), Path(a.codex), 0
    clone = Path(a.git or a.root)
    if not codex.is_dir():
        print(f"MISSING the model folder itself: {codex}")
        return 1
    steps = json.loads(show(clone, a.ref, "tools/art_steps.json"))["steps"]
    words = scriptWords(clone, a.ref, steps)
    text = ""
    for path, form in (("assets/pc_files.txt", str), ("data/city/district_files.json", district)):
        r = git(clone, "show", f"{a.ref}:{path}")  # older branches have neither
        text += form(r.stdout) if r.returncode == 0 else ""
    prep = json.loads(show(clone, a.ref, "assets/codex_art.json"))["prep"]
    for name, picture in bareSheets(prep, codex):
        missing += 1
        print(f"MISSING: {picture} (the surface of {name}, which would be plain grey)")
    for name, what in models(prep, codex, text):
        by = [f for f, w in sorted(words.items()) if what.split("/")[0] in w] or presets(what, codex, words)  # one of them writes it
        missing += not by
        print(f"{'made by ' + ', '.join(by[:3]) if by else 'MISSING'}: {what} ({name})")
    for step, rel in rawFolders(steps, root, codex):
        missing += 1
        print(f"MISSING: {rel} (art step {step})")
    for step, rel in namedFiles(steps, root, lambda p: git(clone, "show", f"{a.ref}:{p}").stdout):
        missing += 1
        print(f"MISSING: {rel} (named by art step {step})")
    bad = listed(text, codex, [root, Path(a.play or a.root)])
    missing += len(bad)
    most = len(bad) if a.all else 40
    for rel, why, pack in bad[:most]:
        print(f"MISSING: {rel}: {why} (from {pack})")
    if len(bad) > most:
        packs = sorted({pack for _, _, pack in bad})
        print(f"MISSING: {len(bad) - most} more files, from: {', '.join(packs)}")
    for pair in a.sums:
        listing, folder = pair.split("=", 1)
        for rel, why in sums(listing, folder):
            missing += 1
            print(f"MISSING: {rel}: {why} ({Path(listing).name})")
    print(f"{missing} missing for {a.ref}")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
