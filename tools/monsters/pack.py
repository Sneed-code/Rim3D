"""Puts a monster in one file for the game and writes what the game's data must know about its body (docs/design/monster-making.md).

  python3 tools/monsters/pack.py <who> <folder with Body.npz, Moves.npz and T_*.png> <out.glb> [--art] [--only-art]

--art writes, from the same skeleton and movements: its entry in assets/animal_art.json, its hitboxes in
data/defs/Hitboxes/MonsterHitboxes.json and the path its grip takes in its grab (`grab.track` in data/defs/Things/Monsters.json), if it has one."""
import json
import os
import sys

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
MODEL = {"Cradle": "PartyCradle"}.get(WHO, WHO)
RIG = Rig(FOLDER, WHO)
MOVES = np.load(FOLDER + "/Moves.npz")
STEPS = 30                                                       # the sim's, a second

# What holds somebody: the bone whose turning they follow, how far round they lie on it, and where in the act it shuts,
# lets go (or has them aboard) and ends.
GRIP = {"PorchLight": {"bone": "Head", "turn": 0, "shuts": 0.50, "lets": 2.60}, "Cradle": {"bone": "Body", "turn": 90, "shuts": 0.55, "lets": 1.92},
        "Undertow": {"bone": "FrontR_Hand", "turn": 0, "shuts": 0.45, "lets": 2.45}}.get(WHO)

# The sim's parts of a four-legged body, by the bones that stand for them. What is left out counts for nothing, as hair does.
LEG = {"PorchLight": ("Upper", "Mid", "Fore"), "Cradle": ("Upper", "Fore"), "Undertow": ("1", "2", "3", "4", "5"), "Clatter": ("Upper", "Fore"), "WidowFig": ("1", "2", "3"), "Tollgate": ("Upper", "Mid", "Fore", "Hand")}[WHO]
ARM = {"PorchLight": ("Upper", "Fore"), "Cradle": ("Upper", "Mid", "Fore"), "Undertow": LEG, "Clatter": LEG, "WidowFig": ("1", "2", "3", "4"), "Tollgate": LEG}[WHO]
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
    "Tollgate": {"head": ["Crown"], "neck": [], "torso": ["Beam"], "front left leg": ["LeafL"], "front right leg": ["LeafR"], "rear left leg": ["L"], "rear right leg": ["R"]},
}[WHO]
WIDE = {"Undertow": {"Body": 0.33}, "Tollgate": {"LeafL": 0.24, "LeafR": 0.24, "Beam": 0.40}}.get(WHO, {})  # where a bone's own girth says too little


def ours(p):
    """A place as the sim has it: ahead, to its left, up (the movements face along x)."""
    return [round(float(q), 3) + 0.0 for q in p]


def pose(clip, seconds):
    f = min(round(seconds * glb.FPS), len(MOVES[clip + "_G"]) - 1)
    return MOVES[clip + "_G"][f].astype(float), MOVES[clip + "_J"][f].astype(float)


def shapes(G, J, low=1.0):
    out = []
    for part, bones in PARTS.items():
        for b in bones:
            chain = [b] if b in RIG.at else [f"{b}_{q}" for q in (ARM if part.startswith("front") else LEG)]
            for name in chain:
                i = RIG.at[name]
                a, z = J[i], J[i] + G[i] @ (RIG.tail[i] - RIG.head[i])
                r = float(RIG.size[i].mean())
                if name == "Head":                               # the whole lantern, not its bone
                    a, z, r = a, a + (z - a) * 3.0, 0.17
                r = WIDE.get(name, r)
                a, z = a.copy(), z.copy()
                a[2], z[2] = max(a[2] * low, r * 0.9), max(z[2] * low, r * 0.9)
                out.append({"part": part, "capsule": ours(a) + ours(z) + [round(r, 3)]})
    return out


def aim(s):
    t = [q["capsule"] for q in s if q["part"] == "torso"]
    return [round(float(np.mean([(c[k] + c[k + 3]) / 2 for c in t])), 2) for k in range(3)]


def hitboxes():
    stand = shapes(*pose("Idle", 0.0))
    stances = {"Standing": stand, "Crouching": shapes(*pose("Idle", 0.0), 0.8), "Prone": shapes(*pose("Death", 9.0))}
    return {"defName": MODEL + "Hitboxes", "source": "Rim3D", "label": "its hitboxes", "body": "QuadrupedAnimal",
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


# What is heard at which moment of a movement, and where on the body. Its cries (idle, hurt, effort, death) are the def's.
SOUNDS = {
    "PorchLight": [("Call", 0.62, "Knock", "Chest2"), ("Call", 0.92, "Knock", "Chest2"), ("Call", 1.22, "Knock", "Chest2"), ("Roar", 0.25, "Roar", "Head"),
                   ("Attack", 0.02, "Out", "Head"), ("AttackL", 0.02, "Out", "Head"), ("AttackBite", 0.02, "Out", "Head"), ("AttackGrab", 0.02, "Out", "Head"), ("AttackGrab", 0.48, "Shut", "Head")],
    "Cradle": [("Roar", 0.15, "Roar", "Body"), ("AttackGrab", 1.40, "Shut", "Body")],
    "Undertow": [("Roar", 0.02, "Roar", "Body"), ("AttackBite", 0.34, "Slap", "Crown"), ("AttackGrab", 1.12, "Dunk", "FrontR_Hand")],
    "Clatter": [("Roar", 0.22, "Rattle", "Body"), ("Attack", 0.16, "Snap", "Jaw"), ("AttackL", 0.15, "Rake", "FrontL_Hand"), ("AttackBite", 0.12, "Whip", "Tail8"), ("Leap", 0.0, "Leap", "Body")],
    "WidowFig": [("Roar", 0.05, "Roar", "Trunk1"), ("Attack", 0.14, "Swing", "ArmL_4"), ("AttackL", 0.14, "Swing", "ArmR_4"), ("AttackBite", 0.24, "Swing", "Crown"), ("AttackBite", 0.46, "Slam", "Body"), ("Death", 0.10, "Crack", "Trunk1"), ("Death", 1.10, "Slam", "Trunk2")],
    "Tollgate": [("Idle", 2.60, "Shut", "DoorL"), ("Roar", 0.30, "Knock", "DoorL"), ("Roar", 0.62, "Knock", "DoorL"), ("Roar", 0.94, "Knock", "DoorL"), ("Roar", 1.12, "Open", "DoorL"), ("Roar", 2.16, "Clap", "DoorL"),
                 ("Attack", 0.02, "Open", "DoorL"), ("Attack", 0.39, "Clap", "DoorL"), ("AttackL", 0.10, "Open", "DoorL"), ("AttackL", 0.86, "Shut", "DoorL"), ("AttackBite", 0.32, "Stamp", "R_Hand"), ("Death", 0.55, "Open", "DoorL"), ("Death", 1.40, "Fall", "Beam")],
}[WHO]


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
             "rig": {"legs": legs, "gait": RIG.rules["gait"], "carry": RIG.rules["carry"], "sever": RIG.rules["sever"]}}
    path = os.path.join(ROOT, "assets/animal_art.json")
    line_in(path, '"imports": [', f'{{"model": "{MODEL}", "file"', "    " + json.dumps(entry))
    line_in(path, '"defs": [', f'{{"def": "{MODEL}"', f'    {{"def": "{MODEL}", "model": "{MODEL}", "scale": 1.0}}')

    path = os.path.join(ROOT, "data/defs/Hitboxes/MonsterHitboxes.json")
    have = [d for d in (json.load(open(path)) if os.path.exists(path) else []) if d["defName"] != MODEL + "Hitboxes"] + [hitboxes()]
    have.sort(key=lambda d: d["defName"])
    open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d) for d in have) + "\n]\n")

    path = os.path.join(ROOT, "data/defs/Things/Monsters.json")
    if GRIP and os.path.exists(path):
        things = json.load(open(path))
        for d in things:
            if d["defName"] == MODEL:
                d["grab"].update(grab())
        open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d) for d in things) + "\n]\n")


if "--only-art" not in sys.argv:
    os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
    glb.write(OUT, MODEL, f"{FOLDER}/T_{WHO}", MODEL, RIG, MOVES, GLOW)
if "--art" in sys.argv or "--only-art" in sys.argv:
    art()
if GRIP:
    g = grab()
    print(WHO, {k: v for k, v in g.items() if k != "track"}, "shuts at", [round(q, 2) for q in ours(grip(GRIP["shuts"]))], "ends at", g["track"][-3:])
