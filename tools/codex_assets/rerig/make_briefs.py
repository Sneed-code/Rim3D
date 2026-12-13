"""Write the per-machine part of each re-rig brief from assets/animal_art.json (the game's own wiring for each mech).

  python tools/codex_assets/rerig/make_briefs.py <out folder> [Mech_Name ...]
Writes <out>/<Name>.md for each machine model used by a def (all of them when no names are given).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
art = json.load(open(os.environ.get("ANIMAL_ART") or os.path.join(ROOT, "assets", "animal_art.json"), encoding="utf-8"))
imports = {e["model"]: e for e in art["imports"] if e.get("model", "").startswith("Mech_")}
used = []
# The defs table: {"def": ..., "model": ...} entries anywhere in the file's lists.
for key, val in art.items():
    if isinstance(val, list):
        for e in val:
            if isinstance(e, dict) and "def" in e and str(e.get("model", "")).startswith("Mech_"):
                if e["model"] not in used:
                    used.append(e["model"])

out = sys.argv[1]
names = sys.argv[2:] or used
os.makedirs(out, exist_ok=True)
for name in names:
    e = imports[name]
    rig = e.get("rig", {})
    game_bones = []
    for k in ("yaw", "pitch", "spin", "muzzle"):
        if k in rig:
            game_bones.append((rig[k], k))
    for b in rig.get("segments", []):
        game_bones.append((b, "segment (body section the game bends to steer)"))
    for b in rig.get("core", {}).get("keep", []):
        game_bones.append((b, "core (the part kept when the wreck breaks up)"))
    for part, bones in rig.get("sever", {}).items():
        for b in bones:
            game_bones.append((b, "sever: shot off when the sim takes the " + part))
    for s in rig.get("shed", []):
        for b in s["bones"]:
            game_bones.append((b, "shed: knocked off below %d%% health" % round(s["below"] * 100)))
    lines = ["# This machine: %s" % name, ""]
    lines.append("Game def(s) using it: " + ", ".join(
        x["def"] for v in art.values() if isinstance(v, list) for x in v
        if isinstance(x, dict) and x.get("model") == name and "def" in x) + ".")
    lines.append("")
    lines.append("## Bone names the game uses (keep them all)")
    if game_bones:
        seen = set()
        for b, why in game_bones:
            lines.append("- `%s`: %s" % (b, why))
            seen.add(b)
    else:
        lines.append("- (none beyond `Root`; keep the existing names anyway so later wiring can use them)")
    lines.append("")
    lines.append("## Clips (glTF action names; keep all, same names and lengths)")
    strike = e.get("strikeAt", {})
    for role, clip in e.get("clips", {}).items():
        s = " strike at %.2f of the clip" % strike[clip] if clip in strike else ""
        lines.append("- `%s` (game role %s)%s" % (clip, role, s))
    if "strikes" in e:
        lines.append("- melee strings use these clips in turn: " + ", ".join(e["strikes"]))
    lines.append("")
    lines.append("## Numbers")
    lines.append("- Walk ground speed %d cm/s (Walk clip), run %d cm/s (Run clip)." % (e.get("walkCm", 0), e.get("gallopCm", 0)))
    if "yaw" in rig:
        lines.append("- Yaw bone `%s`: up to +-%d degrees at %d deg/s." % (rig["yaw"], rig.get("yawLimit", 180), rig.get("yawRate", 90)))
    if "pitch" in rig:
        lines.append("- Pitch bone `%s`: %d to %d degrees." % (rig["pitch"], rig.get("pitchMin", -10), rig.get("pitchMax", 30)))
    if "spin" in rig:
        lines.append("- Spin bone `%s` spins about its own Y axis while firing." % rig["spin"])
    lines.append("")
    lines.append("The game wiring for reference (assets/animal_art.json):")
    lines.append("```json")
    lines.append(json.dumps(e, indent=1))
    lines.append("```")
    with open(os.path.join(out, name + ".md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote", name)
