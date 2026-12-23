"""Wire the 11 Astra-remade war machines into the game data (sneed 2026-12-15, PR 649).

Reads each machine's Astra manifest.json (copied from Rim3D_Codex/_mechs/<Model>/, see install_mechs.py) and writes:
  assets/animal_art.json         every clip by its role, strike times, walk/run speeds, the parts it sheds (and the new
                                 Mech_Disruptor import and def)
  assets/mech_sounds.json        per model: sounds keyed to clip frames (with the bone they come from) and the state cues
                                 the actor plays (aggro, stagger, stunned loop, reboot, dome, damage loops, wreck)
  data/defs/SoundCues/MechsAstra.json  one cue per model sound (<Model>_<Cue>); files come from
                                 game/Content/ThirdParty/Sounds/astra/<Model>_<Cue>/ (install_mechs.py)
  data/defs/Things/Mechanoids.json     each machine's voice slots (idle, hurt, downed, death, dome, EMP, hack)

Run from the repo root: python tools/astra_mechs/wire_mechs.py <folder with <Model>/manifest.json>
It only rewrites the lines it owns, so the files keep their layout.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MODELS = ["Mech_Reaper", "Mech_Lancer", "Mech_Dragoon", "Mech_Centroid", "Mech_Militor", "Mech_Scorcher", "Mech_Termite",
          "Mech_Juggernaut", "Mech_Legionary", "Mech_Centurion", "Mech_Disruptor"]
FPS = 30.0

# State cues the actor plays (AnimalActor.cpp MechSounds): our key -> Astra's cue name.
STATES = {
    "aggro": "Aggro", "alert": "Alert", "hurt": "Hurt", "hurtBad": "HurtBad", "stagger": "Stagger",
    "stunned": "StunnedLoop", "reboot": "Reboot", "death": "Death", "idleLoop": "IdleLoop", "scan": "Scan",
    "turn": "Turn", "step": "Step", "stepRun": "StepRun", "servo": "Servo", "servoAim": "Shared_Servo_Generic",
    "interference": "Interference",
    "domeUp": "ShieldRaise|Shared_Shield_Up", "domeLoop": "ShieldLoop|Shared_Shield_Loop",
    "domeHit": "ShieldHit|Shared_Shield_Hit", "domeDown": "ShieldBreak|Shared_Shield_Down",
    "sparks": "Shared_Sparks_Loop", "fire": "Shared_Fire_Loop", "leak": "Shared_Leak_Loop",
    "shortCircuit": "Shared_ShortCircuit", "plateOff": "Shared_PlateOff", "coreBlast": "Shared_CoreBlast",
    "wreckHeavy": "Shared_WreckCrash_Heavy", "wreckLight": "Shared_WreckCrash_Light",
    "hitBullet": "Shared_Hit_Bullet", "hitHeavy": "Shared_Hit_Heavy", "ricochet": "Shared_Ricochet",
    "empPulse": "EMPPulse", "empCharge": "EMPCharge", "hackLock": "HackLock", "hackLoop": "HackLoop",
}
# Cue loudness by kind: (volume, range m, priority).
LOUD = {"Death": (0.9, 160, 1), "Shared_CoreBlast": (1.0, 220, 0), "Aggro": (0.85, 140, 1), "Alert": (0.7, 110, 2),
        "Shared_WreckCrash_Heavy": (0.95, 160, 1), "EMPPulse": (1.0, 180, 0), "Stomp": (0.9, 90, 1)}


def first_cue(sounds, spec):
    for name in spec.split("|"):
        if name in sounds:
            return name
    return ""


def cue_name(model, cue):
    return f"{model}_{cue}"


def shed_groups(existing, manifest_shed):
    """The rig's `shed` list: the old contract's parts and Astra's Shed_ plates, grouped by the health they go at."""
    at = {}
    for group in existing:
        for bone in group["bones"]:
            at[bone] = group["below"]
    for part in manifest_shed:
        at[part["bone"]] = round(float(part["health"]), 3)
    groups = {}
    for bone, below in at.items():
        groups.setdefault(below, []).append(bone)
    return [{"below": b, "bones": sorted(groups[b])} for b in sorted(groups, reverse=True)]


def import_entry(old, model, m):
    clips = {}
    strike_at = dict(old.get("strikeAt", {})) if old else {}
    for action, c in m["clips"].items():
        role = c.get("role", action)
        clips[role] = action
        if c.get("strikes") and not c.get("loop"):
            frames = c.get("strikeFrames")
            sec = frames[0] / FPS if frames else float(c["strikes"][0]) * float(c["seconds"])
            strike_at[role] = round(sec, 3)
    entry = dict(old) if old else {"model": model, "file": f"assets/raw/codex/{model}/{model}.glb"}
    entry["credit"] = f"Astra (our own model, GPT 6.3 Astra medium; tools/astra_mechs/briefs/{model}.md, from sneed's concept art)"
    entry["clips"] = clips
    entry["strikeAt"] = strike_at
    entry.setdefault("yaw", -90)
    walk = m["clips"].get("Walk", {}).get("speedCmS")
    run = m["clips"].get("Run", {}).get("speedCmS")
    if walk:
        entry["walkCm"] = walk
    if run:
        entry["gallopCm"] = run
    rig = dict(entry.get("rig", {}))
    rig["shed"] = shed_groups(rig.get("shed", []), m.get("shed", []))
    if model == "Mech_Disruptor":
        aim = m["aim"]
        rig.update({"yaw": "Dish_Yaw", "pitch": "Dish_Pitch", "muzzle": "Muzzle", "yawLimit": aim["Dish_Yaw"]["max"],
                    "yawRate": 90, "pitchMin": aim["Dish_Pitch"]["min"], "pitchMax": aim["Dish_Pitch"]["max"],
                    "pitchRate": 60, "shootClip": False,
                    "sever": {"leftLeg": ["LowerLegFL"], "rightLeg": ["LowerLegFR"], "leftLowerLeg": ["FootFL"],
                              "rightLowerLeg": ["FootFR"], "head": ["Head"]}})
    entry["rig"] = rig
    return entry


def rewrite_lines(path, match, make, insert_after=None, new_line=None):
    """Replace the one-line JSON entries `match(obj)` picks with `make(obj)`; optionally add `new_line` after a line."""
    lines = path.read_text(encoding="utf-8").split("\n")
    out = []
    for line in lines:
        body = line.strip()
        if body.startswith("{") and body.rstrip(",").endswith("}"):
            try:
                obj = json.loads(body.rstrip(","))
            except json.JSONDecodeError:
                obj = None
            if obj is not None and match(obj):
                indent = line[: len(line) - len(line.lstrip())]
                line = indent + json.dumps(make(obj), ensure_ascii=False) + ("," if body.endswith(",") else "")
            if obj is not None and insert_after is not None and insert_after(obj) and new_line:
                out.append(line if line.rstrip().endswith(",") else line + ",")
                out.append(line[: len(line) - len(line.lstrip())] + json.dumps(new_line, ensure_ascii=False) + ("," if body.endswith(",") else ""))
                continue
        out.append(line)
    text = "\n".join(out)
    json.loads(text)
    path.write_text(text, encoding="utf-8")


def main():
    src = Path(sys.argv[1])
    manifests = {m: json.loads((src / m / "manifest.json").read_text(encoding="utf-8")) for m in MODELS}
    art_path = ROOT / "assets/animal_art.json"
    art = json.loads(art_path.read_text(encoding="utf-8"))
    has_disruptor = any(i.get("model") == "Mech_Disruptor" for i in art["imports"])
    rewrite_lines(art_path, lambda o: o.get("model") in MODELS and "file" in o,
                  lambda o: import_entry(o, o["model"], manifests[o["model"]]),
                  insert_after=(None if has_disruptor else lambda o: o.get("model") == "Mech_Centurion" and "file" in o),
                  new_line=import_entry(None, "Mech_Disruptor", manifests["Mech_Disruptor"]))
    art = json.loads(art_path.read_text(encoding="utf-8"))
    if not any(d.get("def") == "Mech_Disruptor" for d in art["defs"]):
        rewrite_lines(art_path, lambda o: False, lambda o: o,
                      insert_after=lambda o: o.get("def") == "Mech_Centurion",
                      new_line={"def": "Mech_Disruptor", "model": "Mech_Disruptor", "scale": 1.0})
    art = json.loads(art_path.read_text(encoding="utf-8"))
    def_of_model = {}
    for d in art["defs"]:
        if d.get("model") in MODELS:
            def_of_model.setdefault(d["model"], []).append(d["def"])

    # Sounds: cue defs, the per-model table, the defs' voice slots.
    cues = []
    table = {}
    for model, m in manifests.items():
        sounds = m["sounds"]
        role_of = {a: c.get("role", a) for a, c in m["clips"].items()}
        for cue, s in sounds.items():
            vol, rng, prio = LOUD.get(cue, (0.75 if not s.get("loop") else 0.55, 90 if not s.get("loop") else 40, 2))
            cues.append({"defName": cue_name(model, cue), "label": f"{model[5:].lower()}: {s.get('meaning', cue).lower()}",
                         "loop": bool(s.get("loop")), "volume": vol, "range": rng, "priority": prio,
                         "tone": {"wave": "noise", "hz": 300, "seconds": 0.05},
                         "source": "Astra 6.3 (Stable Audio 3 takes + synthesis), tools/astra_mechs"})
        events = []
        for e in m["events"]:
            sound = e.get("cue") if e.get("cue") in sounds else e.get("sound")
            if sound not in sounds or e.get("clip") not in role_of or sounds[sound].get("loop"):
                continue  # a loop keyed to a frame would never stop: loops are the actor's states only
            ev = {"role": role_of[e["clip"]], "t": round(e["frame"] / FPS, 3), "cue": cue_name(model, sound)}
            if e.get("socket"):
                ev["bone"] = e["socket"]
            events.append(ev)
        events.sort(key=lambda x: (x["role"], x["t"]))
        states = {k: cue_name(model, first_cue(sounds, spec)) for k, spec in STATES.items() if first_cue(sounds, spec)}
        sockets = sorted(b for b in (m["bones"] if isinstance(m["bones"], list) else m["bones"]) if b.startswith("Fx_"))
        table[model] = {"states": states, "events": events, "fx": sockets}
    # Only the cues something plays (Centurion's own shield cues stand in for the shared ones).
    used = {c for t in table.values() for c in list(t["states"].values()) + [e["cue"] for e in t["events"]]}
    cues = [c for c in cues if c["defName"] in used]
    cue_path = ROOT / "data/defs/SoundCues/MechsAstra.json"
    cue_path.write_text("[\n" + ",\n".join("  " + json.dumps(c, ensure_ascii=False) for c in cues) + "\n]\n", encoding="utf-8")
    (ROOT / "assets/mech_sounds.json").write_text(json.dumps({
        "note": "Made by tools/astra_mechs/wire_mechs.py from the Astra manifests: per war-machine model, `events` are "
                "sounds at a time (s) in a clip (by role) from a bone, `states` the cues the actor plays as its state "
                "changes, `fx` its effect bones (Fx_Spark_n, Fx_Smoke_n, Fx_Fire_n, Fx_Leak_n, Fx_Core, Fx_Eye ...).",
        "models": table}, indent=1) + "\n", encoding="utf-8")

    def voiced(obj):
        model = next((m for m, ds in def_of_model.items() if obj.get("defName") in ds), None)
        sounds = manifests[model]["sounds"]
        vis = dict(obj.get("visual", {}))
        snd = dict(vis.get("sound", {}))
        pick = lambda spec: cue_name(model, first_cue(sounds, spec)) if first_cue(sounds, spec) else ""
        for slot, spec in (("idle", "Scan"), ("hurt", "Hurt"), ("downed", "HurtBad"), ("death", "Death"),
                           ("domeHit", "ShieldHit|Shared_Shield_Hit"), ("domeDown", "ShieldBreak|Shared_Shield_Down"),
                           ("domeUp", "ShieldRaise|Shared_Shield_Up"), ("empPulse", "EMPPulse"), ("hack", "HackLock")):
            if pick(spec):
                snd[slot] = pick(spec)
        snd.setdefault("burning", "Pawn_Burning")
        vis["sound"] = snd
        obj["visual"] = vis
        return obj

    all_defs = {d for ds in def_of_model.values() for d in ds}
    rewrite_lines(ROOT / "data/defs/Things/Mechanoids.json", lambda o: o.get("defName") in all_defs, voiced)
    print(f"wired {len(MODELS)} models, {len(cues)} cues, defs {sorted(all_defs)}")


if __name__ == "__main__":
    main()
