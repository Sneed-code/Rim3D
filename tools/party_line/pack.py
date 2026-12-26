"""Puts the Guess in one file for the game: mesh, two materials, skeleton and every movement (docs/design/party-line.md).

  python3 tools/party_line/pack.py <folder with Body.npz, Moves.npz and T_Guess_*.png> <out.glb> [--art]

--art also writes its entry in assets/animal_art.json."""
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb  # noqa: E402
from stride import LEGS, PARTS, RULES, Rig  # noqa: E402

FOLDER, OUT = sys.argv[1], sys.argv[2]
RIG = Rig(FOLDER)


def art():
    """Its entry in assets/animal_art.json: the same rules as in the films."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/animal_art.json")
    moves = np.load(FOLDER + "/Moves.npz")
    pace = {str(n): float(p) for n, p in zip(moves["names"], moves["paces"])}
    legs = []
    for leg in LEGS:
        t = RIG.under[leg] - RIG.head[RIG.at[leg + "_Hand"]]
        legs.append({"bones": [f"{leg}_{p}" for p in PARTS], "tip": [round(float(-t[1]), 4), round(float(t[0]), 4), round(float(t[2]), 4)],
                     "fingers": [[RIG.names[a], RIG.names[b]] for a, b, _ in RIG.fingers[leg]]})
    entry = {"model": "PartyGuess", "file": "assets/raw/codex/PartyGuess/PartyGuess.glb", "credit": "ours (modelled, painted and moved by rule: tools/party_line)", "licence": "ours", "shareable": True,
             "clips": {"Idle": "Idle", "Walk": "Walk", "Gallop": "Run", "Death": "Death", "Attack": "Attack", "AttackL": "AttackL", "AttackBite": "AttackBite", "Hit": "Hit", "Charge": "Charge", "Roar": "Roar"},
             "strikeAt": {"Attack": 0.15, "AttackL": 0.15, "AttackBite": 0.13}, "strikes": ["Attack", "AttackL", "AttackBite"], "yaw": -90, "walkCm": round(pace["Walk"] * 100, 1), "gallopCm": round(pace["Run"] * 100, 1),
             "rig": {"legs": legs, "gait": RULES,
                     "carry": {"limp": [["_Upper", "upperarm"], ["_Mid", "elbow"], ["_Fore", "elbow"], ["_Hand", "hand"]], "bow": {"Chest1": 0.30, "Chest2": 0.20, "Neck1": 0.08, "Neck2": 0.10, "Hind1": -0.45, "Hind2": -0.40}, "throw": {"Neck1": 15, "Neck2": 12, "Neck3": -16, "Ear": -8},
                               "neckFrom": "Neck1", "neckTo": "Ear", "neckRoom": 0.135, "fingerNear": 34, "fingerFar": 46, "blendSeconds": 0.07, "turnDeg": 900, "climbs": True, "flesh": [0.42, 0.25, 0.17]},
                     # What a killing blow takes off it (the sim's front legs count as arms).
                     "sever": {"head": ["Neck2"], "leftArm": ["FrontL_Mid"], "rightArm": ["FrontR_Mid"], "leftLeg": ["BackL_Mid"], "rightLeg": ["BackR_Mid"]}}}
    # A line of its own in each list, so the rest of the file stays as it is written.
    lines = [q for q in open(path).read().split("\n") if '"PartyGuess"' not in q]
    lines.insert(next(i for i, q in enumerate(lines) if q.strip().startswith('"imports": [')) + 1, "    " + json.dumps(entry) + ",")
    lines.insert(next(i for i, q in enumerate(lines) if q.strip().startswith('"defs": [')) + 1, '    {"def": "PartyGuess", "model": "PartyGuess", "scale": 1.0},')
    text = "\n".join(lines)
    json.loads(text)
    open(path, "w").write(text)


glb.write(OUT, "PartyGuess", FOLDER + "/T_Guess", "Guess", RIG, np.load(FOLDER + "/Moves.npz"))
if "--art" in sys.argv:
    art()
