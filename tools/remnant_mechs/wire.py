"""Puts the six Remnant machines of tools/remnant_mechs into the game's data, from what was measured when they were built.

    python3 tools/remnant_mechs/wire.py <folder with <machine>/manifest.json>

It writes, and only touches its own entries in:
  assets/animal_art.json                  each model's clips by role, speeds, strike moments, gun, plates it sheds, limbs shot off
  assets/codex_art.json                   the models as creatures for tools/codex_prep.py
  assets/mech_sounds.json                 sounds timed to the clips, borrowed from the machine nearest in size
  data/defs/Hitboxes/RemnantHitboxes.json measured shapes, upright and collapsed
  data/defs/Things/Mechanoids.json        hitboxes, and the weight the model has
The models themselves need no step of their own: unpacked into the Codex folder, codex_prep.py finds them there.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/astra_mechs"))
from wire_mechs import rewrite_lines  # noqa: E402

CREDIT = "Claude (our own model, Opus 5.6 in Blender; tools/remnant_mechs)"
TWO = {"searer", "regent"}
# whose voice it borrows, and what it hits, shoots and does with (cue names of that machine, or full ones)
VOICE = {"searer": "Lancer", "gazer": "Dragoon", "furnace": "Centurion", "matriarch": "Centurion", "spiker": "Militor", "regent": "Legionary"}
BLOW = {"searer": "ButtStrike", "gazer": "LegStab", "furnace": "Stomp", "matriarch": "LegSwipe", "spiker": "Headbutt", "regent": "BarrelClub"}
STOMP = {"searer": "Stomp", "gazer": "LegStab", "furnace": "Stomp", "matriarch": "Stomp", "spiker": "Headbutt", "regent": "Kick"}
# (yaw bone, pitch bone, yaw limit, yaw rate, pitch from, to, rate); the searer and the regent aim with their Aim clip
GUN = {"gazer": ("Head", "Eye", 60, 120, -20, 30, 90), "furnace": ("TurretYaw", "Gun", 170, 90, -10, 35, 60), "matriarch": ("TurretYaw", "Gun", 170, 120, -10, 35, 80), "spiker": ("Head", "Head", 50, 180, -15, 30, 120)}
EXTRA = {  # (role, moment, cue, bone)
    "searer": [("Aim", 0, "Mech_Lancer_Servo", "Head"), ("Shoot", 0, "Mech_Lancer_LanceCharge", "Muzzle")],
    "gazer": [("Aim", 0, "Mech_Dragoon_Rangefinder", "Eye"), ("Shoot", 0, "Mech_Lancer_LanceShot", "Muzzle")],
    "furnace": [("Cannon_Charge", 0, "Mech_Centurion_ServoBig", "Bore"), ("Cannon_Charge", .6, "Mech_Centurion_ShieldRaise", "Fx_Cannon"), ("Cannon_Charge", 2.4, "Mech_Juggernaut_VentSteam", "Fx_Smoke_1"),
                ("Cannon_Charge", 3.6, "Mech_Centurion_BlasterCharge", "Fx_Cannon"), ("Cannon_Charge", 5.4, "Mech_Centurion_BlasterCharge", "Fx_Cannon"), ("Cannon_Charge", 6.6, "Mech_Lancer_LanceCharge", "Fx_Cannon"),
                ("Cannon_Fire", 0, "Mech_Centurion_Shared_CoreBlast", "Fx_Cannon"), ("Cannon_Fire", .25, "Mech_Juggernaut_Land", None), ("Cannon_Fire", .9, "Mech_Juggernaut_VentSteam", "Fx_Smoke_2"),
                ("Fire_Burst", 0, "Mech_Scorcher_TankHiss", "Fx_Core"), ("Fire_Burst", 1.4, "Mech_Scorcher_TankHiss", "Fx_Core"), ("Fire_Burst", 3.0, "Mech_Scorcher_FlameStart", "Fx_Core"), ("Fire_Burst", 3.8, "Mech_Scorcher_FlameEnd", "Fx_Core")],
    "matriarch": [("Birth", 0, "Mech_Centurion_ServoBig", "Belly"), ("Birth", .7, "Mech_Juggernaut_VentSteam", "Fx_Birth"), ("Birth", 1.9, "Mech_Scorcher_Pounce", "Fx_Birth"), ("Birth", 2.7, "Mech_Centurion_Servo", "Belly")],
    "spiker": [("Emerge", 0, "Mech_Militor_Hop", None), ("Emerge", .7, "Mech_Militor_Servo", None)],
    "regent": [("Aim", 0, "Mech_Legionary_Servo", "HandR"), ("Raise", 0, "Mech_Legionary_ShieldDeploy", "Fx_Hand"), ("Raise", 1.2, "Mech_Centurion_BlasterCharge", "Fx_Hand"), ("Raise", 2.8, "Mech_Centurion_BlasterCharge", "Fx_Hand"), ("Raise", 4.0, "Mech_Legionary_Reboot", "Fx_Hand"),
               ("Dodge_Back", .1, "Mech_Legionary_ServoBig", None), ("Dodge_Back", .95, "Mech_Legionary_Shared_WreckCrash_Light", None)],
}
SHOT = {"furnace": "Mech_Centurion_BlasterShot", "matriarch": "Mech_Centurion_BlasterShot", "spiker": "Mech_Dragoon_NeedleShot", "regent": "Mech_Legionary_NeedleShot"}


def model(n):
    return "Mech_" + n.capitalize()


def sever(n):
    """The parts a body plan can lose, and the bone that goes with each. Four and six legs lose the front ones."""
    if n in TWO:
        out = {"head": ["Head"]}
        for side, s in (("left", "L"), ("right", "R")):
            out.update({f"{side}Forearm": ["Hand" + s], f"{side}Arm": ["Forearm" + s], f"{side}LowerLeg": ["Foot" + s], f"{side}Leg": ["Shin" + s]})
        return out
    return {"leftLeg": ["Shin1L"], "rightLeg": ["Shin1R"], "leftLowerLeg": ["Foot1L"], "rightLowerLeg": ["Foot1R"], "head": ["Head"]}


def art(n, m):
    shed = {}
    for p in m["shed"]:
        shed.setdefault(p["health"], []).append(p["bone"])
    clips = m["clips"]
    strikes = {c: round(v["strike"], 3) for c, v in clips.items() if "strike" in v}
    if n == "furnace":
        strikes["Cannon_Charge"] = 7.5
    rig = {"sever": sever(n), "shed": [{"below": b, "bones": sorted(shed[b])} for b in sorted(shed, reverse=True)]}
    if n in GUN:
        yaw, pitch, limit, rate, lo, hi, prate = GUN[n]
        rig = {"yaw": yaw, "pitch": pitch, "muzzle": "Muzzle", "yawLimit": limit, "yawRate": rate, "pitchMin": lo, "pitchMax": hi, "pitchRate": prate, **rig}
    else:
        rig = {"muzzle": "Muzzle", **rig}
    return {"model": model(n), "file": f"assets/raw/codex/{model(n)}/{model(n)}.glb", "credit": CREDIT, "licence": "ours", "shareable": True,
            "clips": {"Gallop" if c == "Run" else c: c for c in clips}, "strikeAt": strikes, "yaw": -90, "walkCm": clips["Walk"]["speedCmS"], "gallopCm": clips["Run"]["speedCmS"], "rig": rig}


def sounds(n, m, donor):
    v = f"Mech_{VOICE[n]}_"
    heavy = n in ("furnace", "matriarch")
    bones = {b[0] for b in m["bones"]}
    ev = []

    def at(role, t, cue, bone=None):
        ev.append({"role": role, "t": round(t, 3), "cue": cue, **({"bone": bone} if bone else {})})
    for clip, c in m["clips"].items():
        role = "Gallop" if clip == "Run" else clip
        for foot, t in c.get("steps", []):
            at(role, t, v + ("StepRun" if clip == "Run" else "Step"), f"Foot_{foot}")
        for t in c.get("impacts", []):
            at(role, t, v + ("Shared_WreckCrash_Heavy" if heavy and clip.startswith("Death") else "Shared_WreckCrash_Light") if clip.startswith("Death") else v + "Step")
        if clip.startswith("Hit"):
            at(role, 0, v + "Hurt")
        elif clip.startswith("Death"):
            at(role, 0, v + "Death")
        elif clip.startswith("Stagger"):
            at(role, 0, v + "Stagger")
        elif clip in ("Attack", "AttackL"):
            at(role, .05, v + "Servo")
            at(role, c["strike"], v + BLOW[n])
        elif clip == "Stomp_Downed":
            at(role, .05, v + "ServoBig")
            at(role, c["strike"], v + STOMP[n])
        elif clip == "Aggro":
            at(role, .1, v + "Aggro")
        elif clip.startswith("Turn_"):
            at(role, 0, v + "Turn")
        elif clip == "Stunned_Recover":
            at(role, 0, v + "Reboot")
        elif clip == "Idle":
            at(role, .9, v + "Scan", "Head")
            at(role, 3.4, v + "Scan", "Head")
        elif clip == "Shoot" and n in SHOT:
            at(role, 0, SHOT[n], "Muzzle")
    for role, t, cue, bone in EXTRA[n]:
        assert role in m["clips"], (n, role)
        at(role, t, cue, bone)
    missing = [e for e in ev if e.get("bone") and e["bone"] not in bones]
    assert not missing, (n, missing)
    ev.sort(key=lambda e: (e["role"], e["t"]))
    return {"states": dict(donor["states"]), "events": ev, "fx": sorted(b for b in bones if b.startswith("Fx_"))}


def hitboxes(n, m):
    """The measured boxes as body parts. Upright for every stance the game has, and the collapsed machine for lying down."""
    s = m["shapes"]
    r = lambda b: [round(v, 3) for v in b]
    flip = lambda b: [b[0], -b[4], b[2], b[3], -b[1], b[5]]
    parts = [("head", s["head"]), ("torso", s["torso"])]
    parts += [("torso", s[k]) for k in ("belly", "bore", "hips") if k in s]
    if "gun" in s and n not in TWO:
        parts.append(("torso", s["gun"]))
    h, t = s["head"], s["torso"]
    parts.append(("neck", s.get("neck") or [max(t[0], h[0] - .05), h[1] * .6, max(t[2], h[2] - .10), h[0] + .12, h[4] * .6, h[2] + .10]))
    if n in TWO:
        for side, f in (("left", lambda b: b), ("right", flip)):
            for key, part in (("arm", "arm"), ("forearm", "arm"), ("hand", "hand"), ("leg", "leg"), ("shin", "leg"), ("foot", "foot")):
                box = s[key]
                if key == "hand" and side == "right" and "gun" in s:  # the regent's right hand is its gun
                    parts.append((f"{side} {part}", s["gun"]))
                    continue
                parts.append((f"{side} {part}", f(box)))
        body = "Human"
    else:
        back = lambda b, hub: [2 * hub - b[3], b[1], b[2], 2 * hub - b[0], b[4], b[5]]
        hub = {"gazer": 0.0, "furnace": -.2, "matriarch": .1, "spiker": 0.0}[n]
        for side, f in (("left", lambda b: b), ("right", flip)):
            for key in ("leg", "shin", "foot"):
                parts.append((f"front {side} leg", f(s[key])))
                parts.append((f"rear {side} leg", f(back(s[key], hub))))
                if n == "matriarch":  # the middle pair, straight out from the thorax
                    b = s[key]
                    w = (b[3] - b[0]) / 2
                    parts.append((f"rear {side} leg", f([hub - w, b[1], b[2], hub + w, b[4], b[5]])))
        body = "QuadrupedAnimal"
    low = .55
    up = [{"part": p, "box": r(b)} for p, b in parts]
    down = [{"part": p, "box": r([b[0], b[1], b[2] * low, b[3], b[4], b[5] * low])} for p, b in parts]
    mid = round((t[2] + t[5]) / 2, 3)
    muzzle = {"furnace": s["gun"], "matriarch": s["gun"], "regent": s["gun"]}.get(n, h) if "gun" in s else h
    high = (muzzle[2] + muzzle[5]) / 2
    pose = lambda shapes, k: {"aimPoint": [0, 0, round(mid * k, 3)], "muzzleHeight": round(high * k, 3), "shapes": shapes}
    return {"defName": f"{n.capitalize()}Hitboxes", "source": "Rim3D", "label": f"remnant {n} hitboxes", "body": body,
            "ours": ["stances: boxes measured from the model (tools/remnant_mechs), the right side a mirror of the left, the rear legs of the front ones; Prone is the collapsed machine"],
            "stances": {"Standing": pose(up, 1), "Crouching": pose(up, 1), "Prone": pose(down, low)}}


def main():
    src = Path(sys.argv[1])
    names = ["searer", "gazer", "furnace", "matriarch", "spiker", "regent"]
    ms = {n: json.loads((src / n / "manifest.json").read_text()) for n in names}
    path = ROOT / "assets/animal_art.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    have = {i.get("model") for i in data["imports"]}
    defs = {d.get("def") for v in data.values() if isinstance(v, list) for d in v if isinstance(d, dict)}
    after = "Mech_Disruptor"
    for n in names:
        a = model(n)
        if a in have:
            rewrite_lines(path, lambda o: o.get("model") == a and "file" in o, lambda o: art(n, ms[n]))
        else:
            rewrite_lines(path, lambda o: False, lambda o: o, insert_after=lambda o: o.get("model") == after and "file" in o, new_line=art(n, ms[n]))
        if a not in defs:
            rewrite_lines(path, lambda o: False, lambda o: o, insert_after=lambda o: o.get("def") == after, new_line={"def": a, "model": a, "scale": 1.0})
        after = a

    path = ROOT / "assets/codex_art.json"
    text = path.read_text(encoding="utf-8")
    for n in reversed(names):
        if f'"{model(n)}"' not in text:
            text = text.replace('  "Mech_Militor": {\n   "kind": "creature"\n  },\n', f'  "Mech_Militor": {{\n   "kind": "creature"\n  }},\n  "{model(n)}": {{\n   "kind": "creature"\n  }},\n', 1)
    assert all(model(n) in json.loads(text)["prep"] for n in names)
    path.write_text(text, encoding="utf-8")

    path = ROOT / "assets/mech_sounds.json"
    before = path.read_text(encoding="utf-8")
    data = json.loads(before)
    data["models"].update({model(n): sounds(n, ms[n], data["models"][f"Mech_{VOICE[n]}"]) for n in names})
    known = {r["defName"] for f in (ROOT / "data/defs/SoundCues").glob("*.json") for r in json.loads(f.read_text(encoding="utf-8"))}
    used = {e["cue"] for n in names for e in data["models"][model(n)]["events"]} | {c for n in names for c in data["models"][model(n)]["states"].values()}
    assert used <= known, used - known
    path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + ("\n" if before.endswith("\n") else ""), encoding="utf-8")

    boxes = [hitboxes(n, ms[n]) for n in names]
    (ROOT / "data/defs/Hitboxes/RemnantHitboxes.json").write_text("[\n" + ",\n".join("  " + json.dumps(b) for b in boxes) + "\n]\n", encoding="utf-8")

    def thing(d):
        d["race"]["hitboxes"] = d["defName"].split("_")[1] + "Hitboxes"
        if not any(o.startswith("race.hitboxes") for o in d["ours"]):
            d["ours"].append("race.hitboxes: measured from its model")
        return d
    rewrite_lines(ROOT / "data/defs/Things/Mechanoids.json", lambda o: o.get("defName") in {model(n) for n in names}, thing)


if __name__ == "__main__":
    main()
