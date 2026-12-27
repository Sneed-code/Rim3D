"""Puts a monster in one file for the game and writes what the game's data must know about its body (docs/design/monster-making.md).

  python3 tools/monsters/pack.py <who> <folder with Body.npz, Moves.npz and T_*.png> <out.glb> [--art] [--only-art] [--coat bog]

--coat: the same body in another hide (T_<who>_<coat>_*_BaseColor.png), as a model of its own: <who>Bog. One whose looks have shapes of their own
(golems.md) gives the folder that look was baked in, with the Moves.npz of its first one.

--art writes, from the same skeleton and movements: its entry in assets/animal_art.json, its hitboxes in
data/defs/Hitboxes/MonsterHitboxes.json and the path its grip takes in its grab (`grab.track` in data/defs/Things/Monsters.json), if it has one."""
import glob
import json
import os
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(HERE, "../party_line"))
import acts  # noqa: E402
import glb  # noqa: E402
from look import GLOW  # noqa: E402
from rig import Rig  # noqa: E402

ROOT = os.path.join(HERE, "../..")
WHO, FOLDER, OUT = sys.argv[1:4]
COAT = sys.argv[sys.argv.index("--coat") + 1] if "--coat" in sys.argv else ""
MODEL = {"Cradle": "PartyCradle"}.get(WHO, WHO)
# Fire along its limbs, lightning between them (game/Source/Rim3D/AnimalActorLive.cpp), and the light it throws.
LIVE = {"Slagheart": {"burns": [{"bone": "Body", "to": "Chest", "fat": 0.20}, {"bone": "Chest", "to": "Head", "fat": 0.24},
                                *({"bone": f"Arm{s}_{a}", "to": f"Arm{s}_{b}", "fat": 0.085} for s in "LR" for a, b in (("Upper", "Fore"), ("Fore", "Hand")))]},
        "Fulgurite": {"arcs": ["Head", "ArmL_Hand", "ArmR_Hand", "ArmL_Fore", "ArmR_Fore", "ArmL_Upper", "ArmR_Upper", "ArmL_F1b", "ArmR_F1b", "L_Hand", "R_Hand"], "arcsASecond": 14}}
LAMP = {"Firebox": {"bone": "Chest", "colour": [1.0, 0.42, 0.12], "candela": 16, "reachM": 11, "steady": True}, "Slagheart": {"bone": "Belly", "colour": [1.0, 0.45, 0.13], "candela": 22, "reachM": 13, "steady": True},
        "Fulgurite": {"bone": "Chest", "colour": [0.55, 0.70, 1.0], "candela": 9, "reachM": 9, "steady": True}}
COATS = {"Onlooker": ("bog", "ash", "rust", "deep"), "Tor": ("basalt", "sandstone"), "Firebox": ("still", "wreck"), "Hogshead": ("hulk", "charred"), "Slip": ("terracotta", "kaolin"),
         "Gutterfiend": ("basalt", "marble"), "OldGrowth": ("burnt", "blossom"), "Slagheart": ("obsidian", "charcoal"), "Calving": ("black", "moraine"), "Fulgurite": ("volcanic", "rust")}.get(WHO, ())
STONE = ("Tor", "Firebox", "Hogshead", "Slip", "Gutterfiend", "OldGrowth", "Slagheart", "Calving", "Fulgurite")   # docs/design/golems.md: two legs, or none
# The things in data/defs that are this one body, each as big as the number says.
SIZES = {"Onlooker": {"OnlookerYoung": 0.60, "Onlooker": 1.15, "OnlookerOld": 1.60}}.get(WHO, {MODEL: 1.0})
RIG = Rig(FOLDER, WHO)
MOVES = np.load(FOLDER + "/Moves.npz")
STEPS = 30                                                       # the sim's, a second

# What holds somebody: the bone whose turning they follow, how far round they lie on it, and where in the act it shuts,
# lets go (or has them aboard) and ends.
GRIP = {"PorchLight": {"bone": "Head", "turn": 0, "shuts": 0.50, "lets": 2.60}, "Cradle": {"bone": "Body", "turn": 90, "shuts": 0.55, "lets": 1.92},
        "Undertow": {"bone": "FrontR_Hand", "turn": 0, "shuts": 0.45, "lets": 2.45}}.get(WHO)

# The sim's parts of a four-legged body, by the bones that stand for them. What is left out counts for nothing, as hair does.
LEG = {"PorchLight": ("Upper", "Mid", "Fore"), "Cradle": ("Upper", "Fore"), "Undertow": ("1", "2", "3", "4", "5"), "Clatter": ("Upper", "Fore"), "WidowFig": ("1", "2", "3"), "Onlooker": ("1", "2", "3", "4", "5", "Head"),
       "Gutterfiend": ("Upper", "Mid", "Fore"), "Fulgurite": ("Upper", "Mid", "Fore")}.get(WHO, ("Upper", "Fore"))
ARM = {"PorchLight": ("Upper", "Fore"), "Cradle": ("Upper", "Mid", "Fore"), "Undertow": LEG, "Clatter": LEG, "WidowFig": ("1", "2", "3", "4"), "Onlooker": LEG}.get(WHO, ("Upper", "Fore", "Hand"))
PARTS = {
    "PorchLight": {"head": ["Head", "Bulb"], "neck": ["Neck1", "Neck2", "Neck3", "Neck4", "Neck5", "Neck6"], "torso": ["Body", "Chest1", "Chest2"],
                   "front left leg": ["ArmL"], "front right leg": ["ArmR"], "rear left leg": ["L"], "rear right leg": ["R"]},
    "Cradle": {"head": ["Jaw"], "neck": [], "torso": ["Body", "Front", "Hind"], "front left leg": ["ArmL"], "front right leg": ["ArmR"],
               "rear left leg": ["FrontL", "MidL", "BackL"], "rear right leg": ["FrontR", "MidR", "BackR"]},
    "Undertow": {"head": ["Crown"], "neck": [], "torso": ["Body"], "front left leg": ["FrontL"], "front right leg": ["FrontR"],
                 "rear left leg": ["MidL", "BackL"], "rear right leg": ["MidR", "BackR"]},
    "Clatter": {"head": ["Head", "Jaw"], "neck": ["Neck1"], "torso": ["Body", "Chest", "Hips"], "front left leg": ["FrontL"], "front right leg": ["FrontR"], "rear left leg": ["BackL"], "rear right leg": ["BackR"]},
    "WidowFig": {"head": ["Crown"], "neck": [], "torso": ["Body", "Trunk1", "Trunk2"], "front left leg": ["ArmL"], "front right leg": ["ArmR"],
                 "rear left leg": ["FrontL", "MidL", "BackL"], "rear right leg": ["FrontR", "MidR", "BackR"]},
    # Its stalks stand for limbs: high ones for the arms, low ones for the legs. The great eye is its head.
    "Onlooker": {"head": ["Eye", "Jaw"], "neck": [], "torso": ["Body"], "front left leg": ["StalkA", "StalkB", "StalkC"], "front right leg": ["StalkF", "StalkG", "StalkH"],
                 "rear left leg": ["StalkD", "StalkE"], "rear right leg": ["StalkI"]},
    # Its arms are its front legs. What has no legs is hit in its lowest part instead.
    **{w: {"head": {"OldGrowth": ["Crown"], "Gutterfiend": ["Head", "Jaw"]}.get(w, ["Head"]), "neck": ["Neck"] if w in ("Slip", "Gutterfiend") else [],
           "torso": {"OldGrowth": ["Body", "Trunk1", "Trunk2"], "Slagheart": ["Belly", "Chest"]}.get(w, ["Body", "Belly", "Chest"] if w in ("Slip", "Gutterfiend", "Fulgurite") else ["Body", "Chest"]),
           "front left leg": ["ArmL"], "front right leg": ["ArmR"], "rear left leg": ["Body"] if w == "Slagheart" else ["L"], "rear right leg": ["Body"] if w == "Slagheart" else ["R"]} for w in STONE},
}[WHO]
WIDE = {"Undertow": {"Body": 0.33}, "Onlooker": {"Body": 0.52, "Eye": 0.20, "Jaw": 0.24}}.get(WHO, {})  # where a bone's own girth says too little


def ours(p):
    """A place as the sim has it: ahead, to its left, up (the movements face along x)."""
    return [round(float(q), 3) + 0.0 for q in p]


def pose(clip, seconds):
    f = min(round(seconds * glb.FPS), len(MOVES[clip + "_G"]) - 1)
    return MOVES[clip + "_G"][f].astype(float), MOVES[clip + "_J"][f].astype(float)


def shapes(G, J, low=1.0, size=1.0):
    out = []
    for part, bones in PARTS.items():
        for b in bones:
            chain = [b] if b in RIG.at else [f"{b}_{q}" for q in (ARM if part.startswith("front") else LEG)]
            for name in chain:
                i = RIG.at[name]
                a, z = J[i], J[i] + G[i] @ (RIG.tail[i] - RIG.head[i])
                r = float(RIG.size[i].mean())
                if name == "Head" and WHO not in STONE:                               # the whole lantern, not its bone
                    a, z, r = a, a + (z - a) * 3.0, 0.17
                r = WIDE.get(name, r)
                a, z = a.copy(), z.copy()
                a[2], z[2] = max(a[2] * low, r * 0.9), max(z[2] * low, r * 0.9)
                out.append({"part": part, "capsule": ours(a * size) + ours(z * size) + [round(r * size, 3)]})
    return out


def aim(s):
    t = [q["capsule"] for q in s if q["part"] == "torso"]
    return [round(float(np.mean([(c[k] + c[k + 3]) / 2 for c in t])), 2) for k in range(3)]


def hitboxes(thing, size):
    stand = shapes(*pose("Idle", 0.0), 1.0, size)
    stances = {"Standing": stand, "Crouching": shapes(*pose("Idle", 0.0), 0.8, size), "Prone": shapes(*pose("Death", 9.0), 1.0, size)}
    return {"defName": thing + "Hitboxes", "source": "Rim3D", "label": "its hitboxes", "body": "QuadrupedAnimal",
            "ours": ["stances: measured from the skeleton of its model (tools/monsters/pack.py)"],
            "stances": {k: {"aimPoint": aim(v), "muzzleHeight": round(aim(v)[2] + 0.2, 2), "shapes": v} for k, v in stances.items()}}


def grip(seconds):
    """The middle of whoever it holds."""
    G, J = pose("AttackGrab", seconds)

    def at(bone, off):
        i = RIG.at[bone]
        return J[i] + G[i] @ (RIG.head[i] * 0 + off)
    if WHO == "PorchLight":
        return at("Head", np.array((0, 0, -0.34)))               # in the lantern's lower half, where its jaws close
    if WHO == "Undertow":
        i = RIG.at["FrontR_Hand"]
        return J[i] + G[i] @ (RIG.under["FrontR"] - RIG.head[i]) * 1.1
    hands = np.mean([J[RIG.at[f"Arm{s}_Hand"]] + G[RIG.at[f"Arm{s}_Hand"]] @ (RIG.under[f"Arm{s}"] * (1, 1, 0) + (0, 0, RIG.head[RIG.at[f"Arm{s}_Hand"]][2] - 0.10) - RIG.head[RIG.at[f"Arm{s}_Hand"]]) for s in "LR"], 0)
    bed = at("Body", np.array((0, -0.42, 0.30)))
    k = float(np.clip((seconds - 1.38) / 0.45, 0, 1))
    k = k * k * (3 - 2 * k)
    return hands * (1 - k) + bed * k


def grab():
    ends = len(MOVES["AttackGrab_G"]) / glb.FPS
    shuts, lets, end = (round(GRIP["shuts"] * STEPS), round(GRIP["lets"] * STEPS), round(ends * STEPS))
    track = []
    for s in list(range(0, end, 2)) + [end]:
        track += [s] + ours(grip(s / STEPS))
    return {"closeStep": shuts, "flingStep": lets, "endStep": end, "track": track}


def eyes(size):
    """Where each eye that hurts is, for the sim (`gaze.eyes`), and which bone it is, for the drawing. The highest comes first: it is the one it sees with."""
    G, J = pose("Idle", 0.0)
    at = sorted(((RIG.names[i], J[i] + G[i] @ (RIG.tail[i] - RIG.head[i])) for i in range(len(RIG.names)) if RIG.names[i].endswith("_Eye")), key=lambda q: -q[1][2])
    return [n for n, _ in at], [q for _, p in at for q in ours(p * size)]


def line_in(path, start, mark, line):
    lines = [q for q in open(path).read().split("\n") if mark not in q]
    at = next(i for i, q in enumerate(lines) if q.strip().startswith(start))
    end = next(i for i in range(at + 1, len(lines)) if lines[i].strip().startswith("]"))
    if not lines[end - 1].rstrip().endswith((",", "[")):
        lines[end - 1] = lines[end - 1].rstrip() + ","
    lines.insert(end, line)
    text = "\n".join(lines)
    json.loads(text)
    open(path, "w").write(text)


def strike(clip):
    """When a blow lands."""
    return acts.CLIPS[WHO][clip][2]


# What is heard at which moment of a movement, and where on the body. Its cries (idle, hurt, effort, death) are the def's.
SOUNDS = {
    "PorchLight": [("Call", 0.62, "Knock", "Chest2"), ("Call", 0.92, "Knock", "Chest2"), ("Call", 1.22, "Knock", "Chest2"), ("Roar", 0.25, "Roar", "Head"),
                   ("Attack", 0.02, "Out", "Head"), ("AttackL", 0.02, "Out", "Head"), ("AttackBite", 0.02, "Out", "Head"), ("AttackGrab", 0.02, "Out", "Head"), ("AttackGrab", 0.48, "Shut", "Head")],
    "Cradle": [("Roar", 0.15, "Roar", "Body"), ("AttackGrab", 1.40, "Shut", "Body")],
    "Undertow": [("Roar", 0.02, "Roar", "Body"), ("AttackBite", 0.34, "Slap", "Crown"), ("AttackGrab", 1.12, "Dunk", "FrontR_Hand")],
    "Clatter": [("Roar", 0.22, "Rattle", "Body"), ("Attack", 0.16, "Snap", "Jaw"), ("AttackL", 0.15, "Rake", "FrontL_Hand"), ("AttackBite", 0.12, "Whip", "Tail8"), ("Leap", 0.0, "Leap", "Body")],
    "WidowFig": [("Roar", 0.05, "Roar", "Trunk1"), ("Attack", 0.14, "Swing", "ArmL_4"), ("AttackL", 0.14, "Swing", "ArmR_4"), ("AttackBite", 0.24, "Swing", "Crown"), ("AttackBite", 0.46, "Slam", "Body"), ("Death", 0.10, "Crack", "Trunk1"), ("Death", 1.10, "Slam", "Trunk2")],
    "Onlooker": [("Attack", 0.31, "Bite", "Jaw"), ("Roar", 0.20, "Roar", "Body"), ("Call", 0.25, "Call", "Body")],
    "Gutterfiend": [("Roar", 0.02, "Roar", "Head"), ("Attack", 0.05, "Swing", "ArmL_Hand"), ("AttackL", 0.05, "Swing", "ArmR_Hand"), ("AttackBite", 0.16, "Slam", "Head"), ("AttackWings", 0.12, "Flap", "WingL_1"), ("AttackWings", 0.30, "Slam", "WingR_1"),
                    ("Charge", 0.10, "Flap", "WingL_1"), ("Charge", 0.92, "Slam", "Body"), ("Fly", 0.08, "Flap", "WingL_1"), ("Hover", 0.06, "Flap", "WingR_1"), ("Dive", 0.42, "Flap", "WingL_1")],
}.get(WHO) or [("Roar", 0.02, "Roar", "Trunk2" if WHO == "OldGrowth" else "Chest"), ("Attack", strike("Attack") - 0.16, "Swing", "ArmL_Hand"), ("AttackL", strike("AttackL") - 0.14, "Swing", "ArmR_Hand"),
               ("AttackBite", strike("AttackBite") - 0.16, "Swing", "ArmL_Hand"), ("AttackBite", strike("AttackBite"), "Slam", "ArmL_Hand")]


def listed(model, coats):
    """Every model of it stands in the art step codex-models' list too (tools/tests/test_models_named.py)."""
    path = os.path.join(ROOT, "assets/codex_art.json")
    have = json.load(open(path))["prep"]
    new = [q for q in [model] + [model + c.capitalize() for c in coats] if q not in have]
    if new:
        text = open(path).read()
        at = text.index('  "WidowFig": {')
        text = text[:at] + "".join(f'  "{q}": {{\n   "kind": "creature",\n   "lamps": false\n  }},\n' for q in new) + text[at:]
        json.loads(text)
        open(path, "w").write(text)


def steps(clip, least=0.07):
    """When its feet come down, from how high they are in every frame; those that land together make one sound."""
    out = []
    J = MOVES[clip + "_J"]
    for leg in RIG.legs:
        i = RIG.at[RIG.limbs[leg][-1]]
        z = J[:-1, i, 2]
        down = z < z.min() + 0.03
        out += [(f / glb.FPS, RIG.names[i]) for f in range(len(z)) if down[f] and not down[f - 1]]
    kept = []
    for t, bone in sorted(out):
        if not kept or t - kept[-1][0] >= least:
            kept.append((t, bone))
    return kept


def sounds():
    heard = [(role, t, cue, bone) for role, t, cue, bone in SOUNDS]
    heard += [(role, t, "Step", bone) for role, clip in (("Walk", "Walk"), ("Gallop", "Run")) for t, bone in steps(clip)]
    return [{"role": role, "t": round(t, 3), "cue": f"{WHO}_{cue}", "bone": bone} for role, t, cue, bone in heard]


def art():
    pace = {str(n): float(p) for n, p in zip(MOVES["names"], MOVES["paces"])}
    legs = []
    for leg in RIG.legs:
        chain = RIG.limbs[leg]
        t = RIG.under[leg] - RIG.head[RIG.at[chain[-1]]]
        legs.append({"bones": chain, "tip": [round(float(q), 4) for q in (-t[1], t[0], t[2])], "fingers": [[RIG.names[a], RIG.names[b]] for a, b, _ in RIG.fingers[leg]]})
    clips = {k: k for k in acts.CLIPS[WHO]}
    clips.update({"Walk": "Walk", "Gallop": "Run"})
    strikes = {k: v[2] for k, v in acts.CLIPS[WHO].items() if len(v) > 2}
    entry = {"model": MODEL, "file": f"assets/raw/codex/{MODEL}/{MODEL}.glb", "credit": "ours (modelled, painted and moved by rule: tools/monsters)", "licence": "ours", "shareable": True,
             "clips": clips, "strikeAt": strikes, "strikes": list(strikes), "yaw": -90, "walkCm": round(pace["Walk"] * 100, 1), "gallopCm": round(pace["Run"] * 100, 1),
             "sounds": sounds(),
             **({"mouth": {"head": GRIP["bone"], "jaw": GRIP["bone"], "turn": GRIP["turn"], "tip": 0}} if GRIP else {}),
             **({"lamp": {"bone": "Bulb", "colour": [1.0, 0.62, 0.27], "candela": 26, "reachM": 16}} if WHO == "PorchLight" else {}),
             **({"lamp": LAMP[WHO]} if WHO in LAMP and COAT != "wreck" else {}), **({"live": LIVE[WHO]} if WHO in LIVE else {}),
             **({"gaze": {"eyes": eyes(1.0)[0], "great": "Eye"}} if WHO == "Onlooker" else {}),
             **({"drool": {"rest": 0.5, **json.load(open(f"{FOLDER}/Drool.json"))}} if os.path.exists(f"{FOLDER}/Drool.json") else {}),
             "rig": {"legs": legs, "gait": RIG.rules["gait"], "carry": RIG.rules["carry"], "sever": RIG.rules["sever"]}}
    path = os.path.join(ROOT, "assets/animal_art.json")
    line_in(path, '"imports": [', f'{{"model": "{MODEL}", "file"', "    " + json.dumps(entry))
    for coat in COATS:
        own = MODEL + coat.capitalize()
        line_in(path, '"imports": [', f'{{"model": "{own}", "file"', "    " + json.dumps({**entry, "model": own, "file": f"assets/raw/codex/{own}/{own}.glb"}))
    for thing, size in SIZES.items():
        more = f', "variants": {json.dumps([MODEL + c.capitalize() for c in COATS])}' if COATS else ""
        line_in(path, '"defs": [', f'{{"def": "{thing}"', f'    {{"def": "{thing}", "model": "{MODEL}", "scale": {size}{more}}}')

    path = os.path.join(ROOT, "data/defs/Hitboxes/MonsterHitboxes.json")
    have = [d for d in (json.load(open(path)) if os.path.exists(path) else []) if d["defName"] not in [q + "Hitboxes" for q in SIZES]] + [hitboxes(q, k) for q, k in SIZES.items()]
    have.sort(key=lambda d: d["defName"])
    open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d) for d in have) + "\n]\n")

    listed(MODEL, COATS)
    path = os.path.join(ROOT, "data/defs/Things/Monsters.json")
    if GRIP and os.path.exists(path):
        things = json.load(open(path))
        for d in things:
            if d["defName"] == MODEL:
                d["grab"].update(grab())
        open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d) for d in things) + "\n]\n")

    path = os.path.join(ROOT, "data/defs/Things/MonstersFloat.json")
    if WHO == "Onlooker" and os.path.exists(path):
        things = json.load(open(path))
        for d in things:
            d["gaze"]["eyes"] = eyes(SIZES[d["defName"]])[1]
        open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d, ensure_ascii=False) for d in things) + "\n]\n")


if "--only-art" not in sys.argv:
    os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
    if COAT:                                                     # its own colours over the sheets all of them share
        with tempfile.TemporaryDirectory() as own:
            for file in glob.glob(f"{FOLDER}/T_{WHO}_[SH]*_*.png"):
                what = os.path.basename(file).split("_", 2)[2]
                mine = f"{FOLDER}/T_{WHO}_{COAT}_{what}"
                os.symlink(os.path.abspath(mine if os.path.exists(mine) else file), f"{own}/T_{WHO}_{what}")
            glb.write(OUT, MODEL + COAT.capitalize(), f"{own}/T_{WHO}", MODEL + COAT.capitalize(), RIG, MOVES, GLOW, WHO in STONE)
    else:
        glb.write(OUT, MODEL, f"{FOLDER}/T_{WHO}", MODEL, RIG, MOVES, GLOW, WHO in STONE)
if "--art" in sys.argv or "--only-art" in sys.argv:
    art()
if GRIP:
    g = grab()
    print(WHO, {k: v for k, v in g.items() if k != "track"}, "shuts at", [round(q, 2) for q in ours(grip(GRIP["shuts"]))], "ends at", g["track"][-3:])
