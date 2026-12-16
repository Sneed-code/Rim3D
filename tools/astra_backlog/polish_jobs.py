#!/usr/bin/env python3
"""Queues Astra 6.3 HIGH final-quality redos (sneed 2026-12-15: medium one-pass outputs were rushed drafts).

    python3 polish_jobs.py --codex <Rim3D_Codex folder> --queue <PcQueue folder> [--only Name ...] [--dry]
                           [--presets-repo <Windows path of a checkout with tools/presets + the new briefs>]

Two kinds of jobs, both small (about 5-6 models each) and serial within one asset so nothing is rushed:
- presets: the Frontier Tropical kit parts (tools/presets/run_ft.ps1 -Part k), FT_Shell first (it makes the material
  library; every other batch's first part waits for FT_Shell part 1 with "after"), then FT_Sounds and FT_Assembly.
- polish: a replacement for an earlier Astra output in Rim3D_Codex\\_polish\\<Name>\\, made from its original brief
  plus the final-quality rules (tools/astra_final_quality.md, appended by run_astra.py). The original stays where the
  game reads it until a wiring PR points the install at the polished folder.

Job ids sort in priority order (the queue starts side jobs in id order). Plain Python 3; writes job JSON without BOM.
Paths in job commands are Windows paths; --codex/--queue are where this script sees those folders (a mount is fine).
"""
import argparse
import json
import os
import sys
from pathlib import Path

WIN_CODEX = r"C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
TIMEOUT = 360
PER_PART = 6

# (name, source folder under Rim3D_Codex, how to split). Priority order. "kit" = split by the source's pieces list.
POLISH = [
    *[(m, f"_mechs/{m}", "single") for m in ("Mech_Centroid", "Mech_Centurion", "Mech_Disruptor", "Mech_Dragoon",
                                              "Mech_Juggernaut", "Mech_Lancer", "Mech_Legionary", "Mech_Militor",
                                              "Mech_Reaper", "Mech_Scorcher", "Mech_Termite")],
    ("Vanguard", "_suit/Vanguard", "vanguard"),
    ("Tank_Bulwark", "_astra/Tank_Bulwark", "single"),
    ("SP_Kit", "_astra/SP_Kit", "kit"),
    ("GH_Frame", "_glass/GH_Frame", "kit"),
    ("GH_Break", "_glass/GH_Break", "kit"),
    ("WallKit_Steel", "_walls/WallKit_Steel", "kit"),
    ("WallKit_Granite", "_walls/WallKit_Granite_v2", "kit"),
    ("WallKit_Limestone", "_walls/WallKit_Limestone", "kit"),
    ("WallKit_Marble", "_walls/WallKit_Marble", "kit"),
    ("WallKit_Sandstone", "_walls/WallKit_Sandstone_v2", "kit"),
    ("WallKit_Slate", "_walls/WallKit_Slate", "kit"),
    ("WallKit_WoodLog", "_walls/WallKit_WoodLog", "kit"),
    ("WallKit_WoodPlank", "_walls/WallKit_WoodPlank_v2", "kit"),
    ("WS_Shell", "_astra/WS_Shell", "kit"),
    ("WS_Props", "_astra/WS_Props", "kit"),
    ("WS_Decks", "_astra/WS_Decks", "kit"),
    ("RD_Kit", "_roads/RD_Kit", "kit"),
    ("RD_Street", "_roads/RD_Street", "kit"),
    ("RD_Furniture", "_roads/RD_Furniture", "kit"),
]

PRESET_BATCHES = {"FT_Shell": 8, "FT_Base": 7, "FT_Props_Living": 7, "FT_Props_Care": 5, "FT_Props_Work": 7,
                  "FT_Props_Social": 8}

HEAD = """# Final-quality redo: {name}{part}  [Codex Astra 6.3 HIGH]

sneed rejected Astra's recent medium-effort, one-pass outputs as rushed drafts. The current version of this asset is
in `{src}` (READ ONLY: never write there; the game uses it until yours replaces it). Your job: deliver in THIS folder
a complete replacement that meets the FINAL QUALITY rules at the end of this brief, made to the original brief
(below, "Original brief"), with the **same file names, object and part names, pivots, sockets, bones, clips, manifest /
pieces.json fields, materials slots and scale**, so the game's wiring works unchanged. Inputs the original brief names
(concepts, references, layouts, sound libraries) are in `{src}`: read them there.

1. **Audit first.** Render the current version the FINAL QUALITY way (three lights, full-resolution close-ups,
   game distance) and write `critique.md` pass 0: every defect against the original brief and against final quality.
2. **Rebuild and refine.** You may start from its scripts and source files (copy them into `scripts/` here), but
   rebuild everything that is below final quality: geometry and construction, sculpted soft parts, texture resolution
   and texel density, normal/roughness detail, weathering, the wet mask. Then run the refinement passes.
3. **Never regenerate what already passes.** Where something genuinely meets final quality after your critique (often
   sounds, rigs, clip timing), copy it across unchanged and say so in `critique.md`.
4. **Deliver** every file the original delivers (same names), with the contact sheet made from your re-imported
   export, plus `critique.md`. Your final message: at most 10 lines.
{partnote}
---------------------------------------------------------------- Original brief ({src}\\BRIEF.md)

"""

PART_NOTE = """
## This job: part {k} of {n}
{what} The other parts are separate jobs that run one after another in this same folder: never delete or change
their files; in `pieces.json` (or the kit's own list) add or replace only your own entries and keep the rest.
{last}"""


def pieces_count(src):
    for f in ("pieces.json", "kit.json"):
        p = src / f
        if p.exists():
            j = json.loads(p.read_text(encoding="utf-8"))
            if isinstance(j, list):
                return len(j), f
            if isinstance(j.get("pieces"), (list, dict)):
                return len(j["pieces"]), f
    return 0, None


def write_job(queue, job, dry):
    path = queue / "pending" / f"{job['id']}.json"
    if dry:
        print("would queue", job["id"], " ".join(job["cmd"][-4:]))
        return
    tmp = path.with_suffix(".tmp")
    tmp.write_bytes(json.dumps(job, indent=1).encode("utf-8"))
    os.replace(tmp, path)
    print("queued", job["id"])


def polish(a, queue, seq):
    root = Path(a.codex) / "_polish"
    run = WIN_CODEX + r"\_backlog\run_astra.py"
    for name, rel, how in POLISH:
        if a.only and name not in a.only:
            continue
        src = Path(a.codex) / rel
        if not (src / "BRIEF.md").exists():
            print("skip", name, "(no", rel, "BRIEF.md)")
            continue
        winsrc = WIN_CODEX + "\\" + rel.replace("/", "\\")
        original = (src / "BRIEF.md").read_text(encoding="utf-8", errors="replace")
        if how == "single":
            parts = [None]
        elif how == "vanguard":
            parts = [("the suit itself: `Vanguard.glb`, its rig, textures, the pawn build and its clips", False),
                     ("the suit's weapons (`Weapons/`) and the wreck (`Wreck/`), then the job-level contact sheet, "
                      "manifest and report", True)]
        else:
            n, listf = pieces_count(src)
            k = max(1, -(-n // PER_PART))
            parts = []
            for i in range(k):
                lo, hi = i * PER_PART + 1, min(n, (i + 1) * PER_PART)
                parts.append((f"the entries number {lo} to {hi} (in their order) of `{winsrc}\\{listf}`", i == k - 1))
        work = root / name
        if not a.dry:
            work.mkdir(parents=True, exist_ok=True)
        prev = None
        for k, part in enumerate(parts, 1):
            if part is None:
                note, label = "", ""
            else:
                what, last = part
                note = PART_NOTE.format(k=k, n=len(parts), what=f"Make ONLY {what}.",
                                        last="This is the LAST part: also make the asset-level files (the combined "
                                             "GLB if the original has one, `contact_sheet.jpg`, README/REPORT and "
                                             "the full list file) from all parts' work." if last else
                                             f"Your contact sheet is `contact_sheet_P{k}.jpg`; the last part makes "
                                             "the asset-level files.")
                label = f" (part {k}/{len(parts)})"
            brief = HEAD.format(name=name, part=label, src=winsrc, partnote=note) + original
            fname = "BRIEF.md" if part is None else f"BRIEF_P{k}.md"
            if not a.dry:
                (work / fname).write_text(brief, encoding="utf-8")
            want = ["critique.md"] + (["contact_sheet.jpg"] if part is None or part[1] else [f"contact_sheet_P{k}.jpg"])
            cmd = ["python", run, name, "--root", WIN_CODEX + r"\_polish", "--want", *want]
            if part is not None:
                cmd[3:3] = ["--part", str(k)]
            seq[0] += 1
            jid = f"{a.day}-{a.polish_at + seq[0]:06d}-f4e54g-polish-{name.lower()}" + (f"-p{k}" if part else "")
            job = {"id": jid, "name": f"polish-{name}" + (f"-p{k}" if part else ""), "cmd": cmd,
                   "cwd": WIN_CODEX + r"\_backlog", "added": a.added, "timeoutMin": TIMEOUT, "lane": "side",
                   "tag": "pol" + name.lower().replace("_", ""), "thread": "Make Astra iterate to final quality (f4e54g)"}
            if prev:
                job["after"] = [prev]
            write_job(queue, job, a.dry)
            prev = jid


def presets(a, queue):
    repo = a.presets_repo
    ps = repo + r"\tools\presets\run_ft.ps1"
    seq = 0
    ids = {}

    def add(batch, part, after):
        nonlocal seq
        seq += 1
        tail = f"{batch.lower().replace('_', '')}" + (f"-p{part}" if part else "")
        jid = f"{a.day}-{a.presets_at + seq:06d}-f4e54g-{tail}"
        cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ps, "-Batch", batch, "-Repo", repo]
        if part:
            cmd[8:8] = ["-Part", str(part)]
        job = {"id": jid, "name": f"f4e54g-{tail}", "cmd": cmd, "cwd": repo, "added": a.added, "timeoutMin": TIMEOUT,
               "lane": "side", "tag": "ft" + batch.lower().replace("_", ""),
               "thread": "Make Astra iterate to final quality (f4e54g)"}
        if after:
            job["after"] = after
        write_job(queue, job, a.dry)
        return jid

    shell1 = None
    for batch, n in PRESET_BATCHES.items():
        for k in range(1, n + 1):
            after = [shell1] if (shell1 and k == 1 and batch != "FT_Shell") else None
            jid = add(batch, k, after)
            if batch == "FT_Shell" and k == 1:
                shell1 = jid
            ids[batch] = jid
    add("FT_Sounds", 0, None)
    add("FT_Assembly", 0, list(ids.values()))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--codex", required=True)
    ap.add_argument("--queue", required=True)
    ap.add_argument("--only", nargs="*")
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--presets-repo", default=None)
    ap.add_argument("--no-polish", action="store_true")
    ap.add_argument("--day", default="20261215")
    ap.add_argument("--presets-at", type=int, default=231000)
    ap.add_argument("--polish-at", type=int, default=232000)
    ap.add_argument("--added", default="2026-12-15 23:10:00")
    a = ap.parse_args()
    queue = Path(a.queue)
    if not (queue / "pending").is_dir():
        sys.exit(f"no queue at {queue}")
    if a.presets_repo:
        presets(a, queue)
    if not a.no_polish:
        polish(a, queue, [0])


if __name__ == "__main__":
    main()
