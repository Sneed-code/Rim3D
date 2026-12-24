"""Puts the worker machines into the game's data, from what was measured when they were built.

    python3 tools/worker_mechs/wire.py <folder with Machine_*/manifest.json and Sounds/cues.json>

It writes, and only touches its own entries in:
  assets/animal_art.json                 each model's clips by role, speeds, strike moment, plates it sheds, limbs shot off
  assets/codex_art.json                  the models as creatures for tools/codex_prep.py
  assets/mech_sounds.json                sounds timed to the clips, and the cues of its states
  data/defs/SoundCues/WorkerMechs.json   the cues
  data/defs/Hitboxes/WorkerHitboxes.json measured shapes, upright and collapsed
  data/defs/Things/Mechanoids.json       voices, hitboxes and body radius
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/astra_mechs"))
from wire_mechs import rewrite_lines  # noqa: E402

MODELS = ["Machine_Hauler", "Machine_Builder", "Machine_Farmhand", "Machine_Sweeper"]
CREDIT = "Claude (our own model, Opus 5.6 in Blender; tools/worker_mechs)"
SHARED = "Mech_Militor_Shared_"  # damage, fire and wreck sounds every small machine has in common
HAND = {"Machine_Hauler": "Fork", "Machine_Builder": "Hand", "Machine_Farmhand": "Blade"}


def sever(model):
    if model == "Machine_Sweeper":  # six legs on a two-legged body plan: a lost leg takes the front or the middle one
        return {"leftLowerLeg": ["Shin1L"], "leftLeg": ["Thigh2L"], "rightLowerLeg": ["Shin1R"], "rightLeg": ["Thigh2R"], "leftArm": ["BrushArmL"], "rightArm": ["BrushArmR"], "head": ["Head"]}
    foot = "Meta" if model == "Machine_Farmhand" else "Foot"
    out = {}
    for side, s in (("left", "L"), ("right", "R")):
        out.update({f"{side}Forearm": [HAND[model] + s], f"{side}Arm": ["Forearm" + s], f"{side}LowerLeg": [foot + s], f"{side}Leg": ["Shin" + s]})
    out["head"] = ["Head"]
    return out


def art(model, m):
    shed = {}
    for p in m["shed"]:
        shed.setdefault(p["health"], []).append(p["bone"])
    return {"model": model, "file": f"assets/raw/codex/{model}/{model}.glb", "credit": CREDIT, "clips": {"Gallop" if c == "Run" else c: c for c in m["clips"]},
            "strikeAt": {"Attack": round(m["clips"]["Attack"]["strike"], 3)}, "yaw": -90, "walkCm": m["clips"]["Walk"]["speedCmS"], "gallopCm": m["clips"]["Run"]["speedCmS"],
            "rig": {"sever": sever(model), "shed": [{"below": b, "bones": sorted(shed[b])} for b in sorted(shed, reverse=True)]}}


def sounds(model, m):
    bones = {b[0] for b in m["bones"]}
    ev = []

    def at(role, t, cue, bone=None):
        ev.append({"role": role, "t": round(t, 3), "cue": f"{model}_{cue}" if not cue.startswith("Mech_") else cue, **({"bone": bone} if bone else {})})
    for clip, c in m["clips"].items():
        role = "Gallop" if clip == "Run" else clip
        for foot, t in c.get("steps", []):
            at(role, t, "Step", f"Foot_{foot}")
        for t in c.get("impacts", []):
            at(role, t, SHARED + "WreckCrash_Light")
        if clip.startswith("Hit"):
            at(role, 0, "Hurt")
        elif clip.startswith("Death"):
            at(role, 0, "Death")
    for role in ("Stagger_Front", "Stagger_Back"):
        at(role, 0, "Stagger")
    at("Idle", .9 if model != "Machine_Sweeper" else .8, "Scan", "Head")
    at("Idle", 2.9 if model != "Machine_Sweeper" else 1.7, "Scan", "Head")
    at("Attack", .05, "Servo")
    at("Attack", m["clips"]["Attack"]["strike"], {"Machine_Hauler": "Nudge", "Machine_Builder": "Clang", "Machine_Farmhand": "Cut", "Machine_Sweeper": "Hurt"}[model])
    at("Aggro", .15, "Servo")
    if model == "Machine_Hauler":
        at("Work", .10, "Servo")
        at("Work", .62, "Nudge", "ForkL")
        at("Work", 1.0, "Servo")
        at("Work", 1.95, "Nudge", "ForkR")
        at("Work", 2.2, "Nudge", "ForkL")
    if model == "Machine_Builder":
        for role in ("Work", "Work_High"):
            c = m["clips"][role]
            for a, _ in c["weld"]:
                at(role, a, "Weld", "Fx_Weld")
            at(role, c["weld"][-1][1] + .15, "Turret", "HandR")
            for a, _ in c["drive"]:
                at(role, a, "Drive", "HandR")
            at(role, c["drive"][-1][1] + .25, "Turret", "HandR")
    if model == "Machine_Farmhand":
        for i, t in enumerate(m["clips"]["Work"]["cuts"]):
            at("Work", max(0, t - .08), "Cut", ("Fx_BladeR", "Fx_BladeL")[i % 2])
        at("Work", 1.7, "Servo")
        for t in m["clips"]["Work_Sow"]["cuts"]:
            at("Work_Sow", max(0, t - .06), "Sow", "Fx_Seed")
    if model == "Machine_Sweeper":
        at("Work", 0, "Brushes", "Fx_Dust_L")
        for t in (0, .75, 1.5, 2.25):
            at("Work", t, "Step", "Foot_2L")
    missing = [e for e in ev if e.get("bone") and e["bone"] not in bones]
    assert not missing, missing
    own = {"alert": "Alert", "aggro": "Alert", "hurt": "Hurt", "hurtBad": "Stagger", "stagger": "Stagger", "stunned": "StunnedLoop", "reboot": "Reboot", "death": "Death",
           "idleLoop": "IdleLoop", "scan": "Scan", "turn": "Servo", "step": "Step", "stepRun": "Step", "servo": "Servo"}
    if model == "Machine_Hauler":
        own.update(lift="Lift", lower="Lower")
    common = {"sparks": "Sparks_Loop", "fire": "Fire_Loop", "leak": "Leak_Loop", "shortCircuit": "ShortCircuit", "plateOff": "PlateOff", "coreBlast": "CoreBlast",
              "wreckLight": "WreckCrash_Light", "hitBullet": "Hit_Bullet", "hitHeavy": "Hit_Heavy", "ricochet": "Ricochet"}
    ev.sort(key=lambda e: (e["role"], e["t"]))
    return {"states": {**{k: f"{model}_{v}" for k, v in own.items()}, **{k: SHARED + v for k, v in common.items()}}, "events": ev, "fx": sorted(b for b in bones if b.startswith("Fx_"))}


# It has no voice of its own yet, so it hums like the termite, the other heavy machine that breaks walls.
BREACHER = {"states": {"stunned": "Mech_Termite_StunnedLoop", "idleLoop": "Mech_Termite_IdleLoop"}, "fx": [], "events": [{"role": "Mine", "t": t, "cue": f"Mech_Tunneler_{c}", "bone": b} for t, c, b in
                                             ((.14, "Bore", "ClawTipL"), (.19, "Rubble", "ClawTipR"), (1.34, "Bore", "ClawTipR"), (1.39, "Rubble", "ClawTipL"))]}


def hitboxes(model, m):
    """The measured boxes as body parts. Upright for every stance the game has, and the collapsed machine for lying down."""
    s = m["shapes"]
    r = lambda b: [round(v, 3) for v in b]
    flip = lambda b: [b[0], -b[4], b[2], b[3], -b[1], b[5]]
    parts = [("head", s["head"]), ("torso", s["torso"])]
    if "back" in s:
        parts.append(("torso", s["back"]))
    if "hips" in s:
        parts.append(("torso", s["hips"]))
    if "mouth" in s:
        parts.append(("torso", s["mouth"]))
    h, t = s["head"], s["torso"]
    parts.append(("neck", s.get("neck") or [max(t[0], h[0] - .03), h[1] * .6, t[5] - .06, h[3] - .06, h[4] * .6, h[2] + .02]))
    for side, f in (("left", lambda b: b), ("right", flip)):
        for key, part in (("arm", "arm"), ("forearm", "arm"), ("hand", "hand"), ("fork", "hand"), ("brush", "arm"), ("leg", "leg"), ("shin", "leg"), ("foot", "foot")):
            if key in s:
                parts.append((f"{side} {part}", f(s[key])))
        if model == "Machine_Sweeper":  # the other two legs of the side
            for dx in (-.13, .10):
                b = s["leg"]
                parts.append((f"{side} leg", f([b[0] + dx, b[1], b[2], b[3] + dx, b[4], b[5]])))
    low = .55 if model != "Machine_Sweeper" else .8  # how far it comes down when it collapses (its Death clips)
    up = [{"part": p, "box": r(b)} for p, b in parts]
    down = [{"part": p, "box": r([b[0], b[1], b[2] * low, b[3], b[4], b[5] * low])} for p, b in parts]
    mid = round((t[2] + t[5]) / 2, 3)
    name = model.split("_")[1]
    pose = lambda shapes, k: {"aimPoint": [0, 0, round(mid * k, 3)], "muzzleHeight": round(h[2] * k, 3), "shapes": shapes}
    return {"defName": f"{name}Hitboxes", "source": "Rim3D", "label": f"{name.lower()} machine hitboxes", "body": "Human",
            "ours": ["stances: boxes measured from the model (tools/worker_mechs), the right side a mirror of the left; Prone is the collapsed machine"],
            "stances": {"Standing": pose(up, 1), "Crouching": pose(up, 1), "Prone": pose(down, low)}}


def thing(d, m):
    model, name = d["defName"], d["defName"].split("_")[1]
    d["race"]["hitboxes"] = f"{name}Hitboxes"
    d["race"]["bodyRadiusM"] = max(d["race"]["bodyRadiusM"], round(m["size"]["footprintRadiusM"], 2)) if model == "Machine_Hauler" else round(m["size"]["footprintRadiusM"], 2)
    d["note"] = re.sub(r" No model of its own yet:.*$", f" Its own model, {m['size']['heightM']:.2f} m tall (docs/design/worker-mechs.md).", d["note"])
    if not any(o.startswith("race.hitboxes") for o in d["ours"]):
        d["ours"].append("race.hitboxes: measured from its model")
    d["visual"]["sound"] = {"idle": f"{model}_Scan", "hurt": f"{model}_Hurt", "death": f"{model}_Death", "burning": "Pawn_Burning", "downed": f"{model}_Stagger"}
    return d


def main():
    src = Path(sys.argv[1])
    ms = {n: json.loads((src / n / "manifest.json").read_text()) for n in MODELS}
    path = ROOT / "assets/animal_art.json"
    have = {i.get("model") for i in json.loads(path.read_text(encoding="utf-8"))["imports"]}
    after = "Mech_Militor"
    for n in MODELS:
        if n in have:
            rewrite_lines(path, lambda o: o.get("model") == n and "file" in o, lambda o: art(n, ms[n]))
        else:
            rewrite_lines(path, lambda o: False, lambda o: o, insert_after=lambda o: o.get("model") == after and "file" in o, new_line=art(n, ms[n]))
        after = n
    rewrite_lines(path, lambda o: o.get("def") in MODELS, lambda o: {"def": o["def"], "model": o["def"], "scale": 1.0})
    rewrite_lines(path, lambda o: o.get("model") == "Mech_Tunneler" and "file" in o, lambda o: {**o, "clips": {**o["clips"], "Mine": "Mine"}})

    path = ROOT / "assets/codex_art.json"
    text = path.read_text(encoding="utf-8")
    for n in reversed(MODELS):
        if f'"{n}"' not in text:
            text = text.replace('  "Mech_Militor": {\n   "kind": "creature"\n  },\n', f'  "Mech_Militor": {{\n   "kind": "creature"\n  }},\n  "{n}": {{\n   "kind": "creature"\n  }},\n', 1)
    json.loads(text)
    path.write_text(text, encoding="utf-8")

    path = ROOT / "assets/mech_sounds.json"
    before = path.read_text(encoding="utf-8")
    data = json.loads(before)
    data["models"].update({n: sounds(n, ms[n]) for n in MODELS})
    data["models"]["Mech_Tunneler"] = BREACHER
    path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + ("\n" if before.endswith("\n") else ""), encoding="utf-8")

    cues = json.loads((src / "Sounds/cues.json").read_text())
    rows = [{"defName": c, "label": re.sub(r"^(Machine|Mech)_", "", c).replace("Tunneler", "breacher").replace("_", ": ").lower(), "loop": v["loop"], "volume": v["volume"], "range": round(v["range"]), "priority": v["priority"],
             "tone": {"wave": "noise", "hz": 300, "seconds": 0.05}, "source": "Claude, from CC0 Freesound recordings (tools/worker_mechs/make_sounds.py)"} for c, v in cues.items()]
    (ROOT / "data/defs/SoundCues/WorkerMechs.json").write_text("[\n" + ",\n".join("  " + json.dumps(r) for r in rows) + "\n]\n", encoding="utf-8")
    known = {r["defName"] for f in (ROOT / "data/defs/SoundCues").glob("*.json") for r in json.loads(f.read_text(encoding="utf-8"))}
    used = {e["cue"] for n in [*MODELS, "Mech_Tunneler"] for e in data["models"][n]["events"]} | {c for n in MODELS for c in data["models"][n]["states"].values()}
    assert used <= known, used - known

    boxes = [hitboxes(n, ms[n]) for n in MODELS]
    (ROOT / "data/defs/Hitboxes/WorkerHitboxes.json").write_text("[\n" + ",\n".join("  " + json.dumps(b) for b in boxes) + "\n]\n", encoding="utf-8")
    rewrite_lines(ROOT / "data/defs/Things/Mechanoids.json", lambda o: o.get("defName") in MODELS, lambda o: thing(o, ms[o["defName"]]))


if __name__ == "__main__":
    main()
