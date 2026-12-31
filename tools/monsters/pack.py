"""Puts a monster in one file for the game and writes what the game's data must know about its body (docs/design/monster-making.md).

  python3 tools/monsters/pack.py <who> <folder with Body.npz, Moves.npz and T_*.png> <out.glb> [--art] [--only-art] [--coat bog] [--as TrollWar]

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
# Fire along its limbs, lightning between them (game/Source/Rim3D/AnimalActorLive.cpp), and the light it throws.
LIVE = {"Slagheart": {"burns": [{"bone": "Body", "to": "Chest", "fat": 0.20}, {"bone": "Chest", "to": "Head", "fat": 0.24},
                                *({"bone": f"Arm{s}_{a}", "to": f"Arm{s}_{b}", "fat": 0.085} for s in "LR" for a, b in (("Upper", "Fore"), ("Fore", "Hand")))]},
        "Fulgurite": {"arcs": ["Head", "ArmL_Hand", "ArmR_Hand", "ArmL_Fore", "ArmR_Fore", "ArmL_Upper", "ArmR_Upper", "ArmL_F1b", "ArmR_F1b", "L_Hand", "R_Hand"], "arcsASecond": 14}}
LAMP = {"Firebox": {"bone": "Chest", "colour": [1.0, 0.42, 0.12], "candela": 16, "reachM": 11, "steady": True}, "Slagheart": {"bone": "Belly", "colour": [1.0, 0.45, 0.13], "candela": 22, "reachM": 13, "steady": True},
        "Fulgurite": {"bone": "Chest", "colour": [0.55, 0.70, 1.0], "candela": 9, "reachM": 9, "steady": True}}
STONE = ("Tor", "Firebox", "Hogshead", "Slip", "Gutterfiend", "OldGrowth", "Slagheart", "Calving", "Fulgurite")   # docs/design/golems.md: two legs, or none
MODEL = {"Cradle": "PartyCradle", "Huntsman": "SpiderHuntsman", "Widow": "SpiderWidow", "Pale": "SpiderPale"}.get(WHO, WHO)
SPIDERS, MIMICS, SLIMES, LEECHES = ("Huntsman", "Widow", "Pale"), ("MimicChest", "MimicCrate"), ("SlimeCube", "SlimeOoze", "SlimeTar"), ("Mindleech", "MindElder", "MindHusk")
HARD_MARKS = (*MIMICS, *LEECHES)                                  # mostly box or robe: those take the marks, not the skin (marks.py --slot 1)
DEAD = ("Skeleton", "DeadGuard", "DeadKnight")
KIN = next((n for n, all_ in (("Spider", SPIDERS), ("Mimic", MIMICS), ("Slime", SLIMES), ("Leech", LEECHES), ("Dead", DEAD)) if WHO in all_), WHO)      # what it moves and sounds like
COATS = {"Onlooker": ("bog", "ash", "rust", "deep"), "Tor": ("basalt", "sandstone"), "Firebox": ("still", "wreck"), "Hogshead": ("hulk", "charred"), "Slip": ("terracotta", "kaolin"),
         "Gutterfiend": ("basalt", "marble"), "OldGrowth": ("burnt", "blossom"), "Slagheart": ("obsidian", "charcoal"), "Calving": ("black", "moraine"), "Fulgurite": ("volcanic", "rust"),
         "Huntsman": ("ash", "ember"), "Widow": ("bone",), "SlimeCube": ("amber",), "SlimeOoze": ("rose", "blue"), "Mindleech": ("ivory", "umber"), "MindHusk": ("ashen",), "MimicChest": ("painted",), "MimicCrate": ("sand", "navy"), "Troll": ("bog", "stone", "ash", "clay"), **dict.fromkeys(("Lich", "Wraith", *DEAD), ("drowned", "ember", "frost"))}.get(WHO, ())
# No two alike: how much one may differ from the next (animal_art.json "vary"; marks: rakes, cuts, burns, shot holes of marks.py).
_TROLL = {"build": {"Belly": [0.90, 1.16], "Arm": [0.96, 1.07], "Head": [0.94, 1.10], "Ear": [0.72, 1.25], "Nose": [0.85, 1.3]}, "tint": [[1, 1, 1], [0.62, 0.74, 0.52], [1.38, 1.05, 0.80], [0.58, 0.66, 0.84], [1.42, 1.34, 1.08]]}
_SPIDER = {"build": {"Belly": [0.80, 1.26], "Jaw": [0.90, 1.16], "Palp": [0.88, 1.14]}, "tint": [[1, 1, 1], [0.48, 0.46, 0.50], [1.45, 0.92, 0.62], [1.35, 1.30, 1.20], [0.82, 0.95, 0.70]]}
_LUMPS = lambda least, most: {f"Net{x}{y}{z}": [least, most] for z in (2, 3) for x in range(4) for y in range(4)}      # its upper half bulges here and there; below that it would sink into the floor
_LEECH = {"build": {"Head": [0.93, 1.09], "Feeler*": [0.86, 1.18]}}
VARY = {"TrollYoung": {**_TROLL, "size": [0.86, 1.14], "marks": [[0, 0.5], [0, 0.6], [0, 0.4], [0, 0.3]]}, "Troll": {**_TROLL, "size": [0.90, 1.12], "marks": [[0, 1], [0, 1], [0, 1], [0, 1]]},
        "TrollWar": {**_TROLL, "size": [0.95, 1.10], "marks": [[0.4, 1], [0.5, 1], [0, 0.8], [0.4, 1]]}, "TrollRiver": {**_TROLL, "size": [0.92, 1.08], "marks": [[0, 1], [0, 0.6], [0, 0.2], [0, 0.6]]},
        # The dead (marks.py --brushes chip,moss,soot,hole): old bone from different ground.
        **{q: {"size": [0.93, 1.07], "tint": [[1, 1, 1], [0.80, 0.70, 0.50], [0.68, 0.76, 0.62], [1.22, 1.20, 1.14], [0.50, 0.44, 0.40]], "marks": [[0, 1], [0, 0.8], [0, 0.8], [0, 1]]} for q in DEAD},
        "Lich": {"size": [0.97, 1.05], "tint": [[1, 1, 1], [0.88, 0.84, 0.74], [1.05, 1.04, 1.0]], "marks": [[0, 1], [0, 0.4], [0, 0.8], [0, 0.6]]}, "Wraith": {"size": [0.92, 1.10], "tint": [[1, 1, 1], [0.85, 0.88, 0.95], [1.05, 0.98, 0.9]]},
        # Golems and their like: put together by hand or grown, so one arm is not as long as the other and no two heads sit alike.
        "Tor": {"size": [0.88, 1.14], "build": {"Head": [0.78, 1.30], "ArmL": [0.88, 1.13], "ArmR": [0.88, 1.13], "Chest": [0.94, 1.08]}, "tint": [[1, 1, 1], [0.52, 0.55, 0.60], [1.45, 1.18, 0.82], [1.25, 0.92, 0.72], [1.40, 1.42, 1.42]], "marks": [[0, 1], [0, 1], [0, 0.6], [0, 0.8]]},
        "Firebox": {"size": [0.93, 1.09], "glow": [0.35, 1.3], "build": {"Head": [0.86, 1.18], "ArmL": [0.92, 1.09], "ArmR": [0.92, 1.09]}, "tint": [[1, 1, 1], [0.60, 0.64, 0.72], [1.70, 1.10, 0.78], [1.10, 1.30, 1.20], [1.6, 1.55, 1.5]], "marks": [[0, 1], [0, 1], [0, 1], [0, 0.8]]},
        "Hogshead": {"size": [0.90, 1.12], "build": {"Head": [0.82, 1.22], "ArmL": [0.90, 1.11], "ArmR": [0.90, 1.11], "Chest": [0.93, 1.10]}, "tint": [[1, 1, 1], [0.48, 0.42, 0.40], [1.50, 1.20, 0.86], [1.30, 1.34, 1.36], [1.35, 0.80, 0.60]], "marks": [[0, 1], [0, 1], [0, 0.8], [0, 0.8]]},
        "Slip": {"size": [0.86, 1.16], "build": {"Belly": [0.90, 1.16], "Head": [0.84, 1.24], "ArmL": [0.88, 1.13], "ArmR": [0.88, 1.13], "Neck": [0.9, 1.1]}, "tint": [[1, 1, 1], [0.55, 0.52, 0.54], [1.40, 0.92, 0.68], [1.35, 1.35, 1.30], [1.05, 1.08, 0.80]], "marks": [[0, 0.9], [0, 0.7], [0, 1], [0, 1]]},
        "Gutterfiend": {"size": [0.86, 1.16], "build": {"Head": [0.86, 1.20], "Jaw": [0.90, 1.2], "Wing": [0.92, 1.12], "Tail1": [0.85, 1.2], "Belly": [0.92, 1.12]}, "tint": [[1, 1, 1], [0.50, 0.53, 0.58], [1.40, 1.16, 0.84], [0.95, 1.12, 0.80], [1.45, 1.45, 1.42]], "marks": [[0, 1], [0, 1], [0, 1], [0, 0.6]]},
        "OldGrowth": {"size": [0.82, 1.18], "build": {"Bough*": [0.62, 1.22], "ArmL": [0.90, 1.12], "ArmR": [0.90, 1.12], "Crown": [0.92, 1.10]}, "tint": [[1, 1, 1], [0.55, 0.50, 0.46], [1.40, 1.12, 0.84], [0.90, 1.12, 0.76], [1.40, 1.44, 1.46]], "marks": [[0, 1], [0.1, 0.8], [0, 0.6], [0, 0.8]]},
        "Slagheart": {"size": [0.86, 1.16], "glow": [0.4, 1.25], "build": {"Head": [0.82, 1.24], "ArmL": [0.89, 1.13], "ArmR": [0.89, 1.13], "Belly": [0.92, 1.12]}, "tint": [[1, 1, 1], [0.45, 0.46, 0.50], [1.60, 1.10, 0.95], [1.50, 1.48, 1.45]], "marks": [[0, 0.8], [0, 1], [0, 1], [0, 0.6]]},
        "Calving": {"size": [0.86, 1.16], "build": {"Head": [0.78, 1.28], "ArmL": [0.88, 1.13], "ArmR": [0.88, 1.13], "Chest": [0.93, 1.10]}, "tint": [[1, 1, 1], [0.62, 0.82, 1.05], [0.72, 1.00, 0.92], [1.18, 1.16, 1.14], [0.70, 0.72, 0.76]], "marks": [[0, 1], [0, 1], [0, 1], [0, 1]]},
        "Fulgurite": {"size": [0.88, 1.14], "build": {"Head": [0.84, 1.24], "ArmL": [0.89, 1.13], "ArmR": [0.89, 1.13], "Belly": [0.93, 1.10]}, "tint": [[1, 1, 1], [0.55, 0.64, 0.74], [1.50, 1.10, 0.74], [0.90, 1.25, 0.98], [1.45, 1.45, 1.45]], "marks": [[0, 0.8], [0, 1], [0, 0.7], [0, 0.6]]},
        # What lives in the dark (docs/design/dungeon-monsters.md). A spider's belly tells how well it has eaten; no legs, no lids: feet and teeth would no longer meet.
        "SpiderHuntsmanYoung": {**_SPIDER, "size": [0.80, 1.22], "marks": [[0, 0.4], [0, 0.4], [0, 0.6], [0, 0.3]]}, "SpiderHuntsman": {**_SPIDER, "size": [0.84, 1.18], "marks": [[0, 1], [0, 1], [0, 0.9], [0, 0.8]]},
        "SpiderWidow": {**_SPIDER, "size": [0.86, 1.16], "build": {**_SPIDER["build"], "Belly": [0.76, 1.24]}, "tint": [[1, 1, 1], [1.8, 1.05, 0.75], [0.75, 0.85, 1.25], [1.6, 1.6, 1.5]], "marks": [[0, 0.8], [0, 1], [0, 0.7], [0, 0.6]]},
        "SpiderPale": {**_SPIDER, "size": [0.88, 1.14], "tint": [[1, 1, 1], [0.62, 0.58, 0.56], [1.08, 0.88, 0.78], [0.78, 0.92, 0.86]], "marks": [[0, 1], [0, 1], [0, 0.8], [0, 0.8]]},
        "MimicChest": {"size": [0.90, 1.12], "build": {"Tongue1": [0.84, 1.22]}, "tint": [[1, 1, 1], [0.50, 0.42, 0.38], [1.50, 1.28, 0.98], [1.25, 0.78, 0.60], [1.10, 1.20, 1.22]], "marks": [[0, 1], [0, 0.9], [0, 0.8], [0, 0.8]]},
        "MimicCrate": {"size": [0.92, 1.10], "build": {"Tongue1": [0.84, 1.22]}, "tint": [[1, 1, 1], [1.30, 1.12, 0.95], [0.85, 0.95, 0.82], [0.52, 0.50, 0.50]], "marks": [[0, 1], [0, 0.6], [0, 0.9], [0, 0.9]]},
        # Slimes: how much they have eaten and of what; the tar drags in what it crawls through.
        **{q: {"size": size, **({"build": _LUMPS(0.86, 1.24)} if "Ooze" in q else {}), "tint": [[1, 1, 1], [0.60, 1.10, 0.80], [1.40, 1.15, 0.65], [0.70, 0.85, 1.30], [0.65, 0.62, 0.60]]} for q, size in (("SlimeCubeSmall", [0.82, 1.2]), ("SlimeCube", [0.88, 1.12]), ("SlimeOozeSmall", [0.78, 1.25]), ("SlimeOoze", [0.84, 1.18]))},
        "SlimeTar": {"size": [0.86, 1.16], "build": _LUMPS(0.90, 1.14), "tint": [[1, 1, 1], [1.35, 1.10, 0.85], [0.88, 1.0, 1.22]], "marks": [[0, 0.8], [0, 0.7], [0, 1], [0, 0.8]]},
        # Mindleeches: the robes take the marks, and each has its own wear of them.
        "Mindleech": {**_LEECH, "size": [0.93, 1.08], "tint": [[1, 1, 1], [1.35, 0.72, 0.72], [0.70, 1.02, 0.95], [0.62, 0.60, 0.68], [1.35, 1.15, 0.90]], "marks": [[0, 0.7], [0, 0.4], [0, 0.9], [0, 0.6]]},
        "MindElder": {**_LEECH, "size": [0.96, 1.08], "tint": [[1, 1, 1], [1.25, 0.85, 0.75], [0.75, 0.88, 1.05], [0.72, 0.68, 0.66]], "marks": [[0, 0.6], [0, 0.6], [0, 0.8], [0, 0.6]]},
        "MindHusk": {**_LEECH, "size": [0.90, 1.08], "tint": [[1, 1, 1], [1.18, 1.0, 0.75], [0.72, 0.92, 0.78], [0.62, 0.58, 0.60]], "marks": [[0.2, 1], [0, 1], [0.3, 1], [0.1, 1]]}}
# What each of the four kinds on a model's sheet looks like (M_BodyMarks): its brush, its colour and how much it covers, how far it is sunk in (below 0: it lies on top), how rough it is.
_SKIN = lambda rgb: [("rake", [*rgb, 0.55], 1, 0.55), ("cut", [*rgb, 0.55], 1, 0.5), ("burn", [*(0.8 * q for q in rgb), 0.55], 0.8, 0.6), ("hole", [*(0.6 * q for q in rgb), 0.6], 1, 0.6)]
_BONE = [("chip", [0.46, 0.40, 0.30, 0.6], 1, 0.85), ("moss", [0.06, 0.09, 0.03, 0.85], -0.6, 0.95), ("soot", [0.02, 0.018, 0.016, 0.7], 0, 0.9), ("hole", [0.05, 0.04, 0.03, 0.8], 1, 0.9)]
_ROCK = lambda fresh: [("chip", [*fresh, 0.7], 1, 0.9), ("moss", [0.055, 0.085, 0.025, 0.88], -0.7, 0.96), ("soot", [0.02, 0.019, 0.018, 0.7], 0, 0.92), ("rake", [*fresh, 0.6], 1, 0.85)]
_KINDS = {"Troll": _SKIN((0.42, 0.24, 0.20)), "TrollWar": _SKIN((0.42, 0.24, 0.20)), "TrollRiver": _SKIN((0.40, 0.27, 0.23)), **dict.fromkeys((*DEAD, "Lich"), _BONE),
          "Tor": _ROCK((0.40, 0.37, 0.33)), "Gutterfiend": _ROCK((0.46, 0.43, 0.37)),
          "Firebox": [("rake", [0.36, 0.34, 0.32, 0.6], 0.8, 0.35), ("burn", [0.20, 0.065, 0.018, 0.8], -0.3, 0.95), ("soot", [0.015, 0.014, 0.013, 0.8], 0, 0.9), ("hole", [0.03, 0.026, 0.022, 0.85], 1, 0.6)],
          "Hogshead": [("cut", [0.40, 0.25, 0.12, 0.75], 1, 0.85), ("moss", [0.05, 0.08, 0.025, 0.85], -0.6, 0.96), ("soot", [0.015, 0.013, 0.012, 0.8], 0, 0.9), ("hole", [0.05, 0.03, 0.018, 0.85], 1, 0.9)],
          "Slip": [("rake", [0.22, 0.14, 0.09, 0.5], 1, 0.45), ("moss", [0.06, 0.08, 0.03, 0.8], -0.6, 0.95), ("burn", [0.42, 0.33, 0.25, 0.75], -0.2, 0.96), ("chip", [0.30, 0.20, 0.13, 0.6], 1, 0.9)],
          "OldGrowth": [("cut", [0.42, 0.28, 0.15, 0.75], 1, 0.85), ("moss", [0.05, 0.095, 0.02, 0.92], -1, 0.97), ("soot", [0.012, 0.011, 0.010, 0.85], 0, 0.92), ("hole", [0.03, 0.02, 0.012, 0.85], 1, 0.9)],
          "Slagheart": [("chip", [0.05, 0.045, 0.045, 0.7], 1, 0.35), ("burn", [0.34, 0.31, 0.29, 0.7], -0.3, 0.97), ("soot", [0.012, 0.011, 0.011, 0.8], 0, 0.95), ("rake", [0.20, 0.17, 0.15, 0.5], 1, 0.7)],
          "Calving": [("chip", [0.72, 0.82, 0.88, 0.7], 1, 0.6), ("burn", [0.86, 0.90, 0.94, 0.85], -0.6, 0.85), ("soot", [0.11, 0.085, 0.06, 0.55], 0, 0.9), ("rake", [0.75, 0.85, 0.90, 0.6], 1, 0.55)],
          "Fulgurite": [("chip", [0.50, 0.52, 0.48, 0.55], 1, 0.25), ("burn", [0.40, 0.29, 0.17, 0.85], -0.6, 0.97), ("soot", [0.03, 0.026, 0.022, 0.65], 0, 0.9), ("rake", [0.45, 0.42, 0.36, 0.5], 1, 0.6)],
          # Bald patches, old cuts, dust of the ground it lives in, mould.
          **dict.fromkeys(("Huntsman", "Widow"), [("burn", [0.20, 0.13, 0.10, 0.6], 0.5, 0.7), ("cut", [0.36, 0.22, 0.17, 0.6], 1, 0.5), ("soot", [0.17, 0.135, 0.10, 0.6], 0, 0.96), ("hole", [0.12, 0.05, 0.035, 0.75], 1, 0.35)]),
          "Pale": [("burn", [0.30, 0.17, 0.15, 0.5], 0.5, 0.6), ("cut", [0.34, 0.16, 0.14, 0.6], 1, 0.45), ("soot", [0.10, 0.08, 0.065, 0.6], 0, 0.96), ("hole", [0.10, 0.03, 0.025, 0.75], 1, 0.3)],
          "MimicChest": [("cut", [0.40, 0.25, 0.12, 0.75], 1, 0.85), ("moss", [0.05, 0.08, 0.025, 0.85], -0.6, 0.96), ("soot", [0.05, 0.038, 0.028, 0.8], 0, 0.93), ("burn", [0.02, 0.017, 0.015, 0.85], 0.4, 0.95)],
          "MimicCrate": [("rake", [0.34, 0.33, 0.32, 0.7], 0.8, 0.4), ("moss", [0.20, 0.17, 0.13, 0.7], -0.2, 0.97), ("soot", [0.10, 0.07, 0.045, 0.8], 0, 0.95), ("burn", [0.17, 0.06, 0.02, 0.85], -0.2, 0.95)],
          "SlimeTar": [("chip", [0.20, 0.15, 0.10, 0.85], -0.5, 0.97), ("moss", [0.13, 0.11, 0.09, 0.6], -0.2, 0.95), ("soot", [0.19, 0.145, 0.095, 0.85], -0.4, 0.97), ("burn", [0.10, 0.075, 0.05, 0.7], -0.4, 0.9)],
          # Robes: slashed and sewn, mouldy from above, muddy from the hem up, stained.
          **dict.fromkeys(LEECHES, [("cut", [0.10, 0.075, 0.06, 0.8], 1, 0.9), ("moss", [0.15, 0.15, 0.12, 0.55], 0, 0.97), ("soot", [0.075, 0.055, 0.038, 0.85], -0.2, 0.96), ("burn", [0.055, 0.012, 0.010, 0.75], 0, 0.6)])}
MARKS = {k: {"brushes": [q[0] for q in v], "colours": [[round(c, 3) for c in q[1]] for q in v], "deep": [q[2] for q in v], "rough": [q[3] for q in v]} for k, v in _KINDS.items()}
# The things in data/defs that are this one body, each as big as the number says.
SIZES = {"Onlooker": {"OnlookerYoung": 0.60, "Onlooker": 1.15, "OnlookerOld": 1.60}, "Huntsman": {"SpiderHuntsmanYoung": 0.42, "SpiderHuntsman": 1.0}, "Widow": {"SpiderWidow": 1.0},
         "SlimeOoze": {"SlimeOozeSmall": 0.45, "SlimeOoze": 1.0}, "SlimeCube": {"SlimeCubeSmall": 0.5, "SlimeCube": 1.0}, "Troll": {"TrollYoung": 0.62, "Troll": 1.0}}.get(WHO, {MODEL: 1.0})
if "--as" in sys.argv:                                            # the same body with things on it (wear_gear.py), a creature of its own
    MODEL = sys.argv[sys.argv.index("--as") + 1]
    COATS, SIZES = (), {MODEL: 1.0}
RIG = Rig(FOLDER, WHO)
MOVES = np.load(FOLDER + "/Moves.npz")
STEPS = 30                                                       # the sim's, a second

# What holds somebody: the bone whose turning they follow, how far round they lie on it, and where in the act it shuts,
# lets go (or has them aboard) and ends.
GRIP = {"PorchLight": {"bone": "Head", "turn": 0, "shuts": 0.50, "lets": 2.60}, "Cradle": {"bone": "Body", "turn": 90, "shuts": 0.55, "lets": 1.92},
        "Undertow": {"bone": "FrontR_Hand", "turn": 0, "shuts": 0.45, "lets": 2.45},
        "Spider": {"bone": "Front", "turn": 0, "shuts": 0.45, "lets": 2.50}, "Mimic": {"bone": "Root", "turn": 0, "shuts": 0.44, "lets": 2.76},
        "Slime": {"bone": "Body", "turn": 0, "shuts": 0.55, "lets": 2.92}, "Leech": {"bone": "Chest", "turn": 0, "shuts": 0.36, "lets": 2.75}, "Troll": {"bone": "ArmR_Hand", "turn": 0, "shuts": 0.42, "lets": 2.30}}.get(KIN)
# Where the middle of whoever it holds is, as (seconds, across, ahead -, up) in the space it was made in, for those that hold them in a way no one bone follows.
HELD = {"Mimic": [(0, 0, -1.30, 1.00), (0.44, 0, -1.05, 1.03), (0.62, 0, -1.02, 1.05), (1.02, 0, -0.20, 1.00), (2.55, 0, -0.20, 1.00), (2.76, 0, -1.90, 1.05), (3.4, 0, -1.90, 0.90)],
        "SlimeCube": [(0, 0, -1.60, 0.90), (0.55, 0, -1.25, 0.92), (0.95, 0, -0.30, 1.00), (2.70, 0.05, -0.10, 1.05), (2.95, 0, -1.70, 0.90), (3.6, 0, -1.75, 0.80)],
        "SlimeOoze": [(0, 0, -1.45, 0.85), (0.55, 0, -1.15, 0.80), (0.95, 0, -0.25, 0.62), (2.70, 0, -0.10, 0.62), (2.95, 0, -1.60, 0.80), (3.6, 0, -1.65, 0.70)],
        "SlimeTar": [(0, 0, -1.25, 0.90), (0.55, 0, -1.00, 0.92), (0.95, 0, -0.42, 0.95), (2.70, 0, -0.38, 0.98), (2.95, 0, -1.40, 0.85), (3.6, 0, -1.45, 0.75)],
        "Leech": [(0, 0, -0.95, 0.95), (0.36, 0, -0.80, 0.97), (0.95, 0, -0.46, 1.00), (2.72, 0, -0.46, 1.02), (2.95, 0, -0.60, 0.70), (3.8, 0, -0.70, 0.35)]}
HELD = HELD.get(WHO, HELD.get(KIN))

# The sim's parts of a four-legged body, by the bones that stand for them. What is left out counts for nothing, as hair does.
LEG = {"PorchLight": ("Upper", "Mid", "Fore"), "Cradle": ("Upper", "Fore"), "Undertow": ("1", "2", "3", "4", "5"), "Clatter": ("Upper", "Fore"), "WidowFig": ("1", "2", "3"), "Onlooker": ("1", "2", "3", "4", "5", "Head"),
       "Spider": ("0", "1", "2", "3", "4"), "Mimic": ("1", "2"), "Slime": (), **dict.fromkeys(("Leech", "Troll", "Lich", "Wraith", "Dead"), ("Upper", "Fore")),
       "Gutterfiend": ("Upper", "Mid", "Fore"), "Fulgurite": ("Upper", "Mid", "Fore")}.get(KIN, ("Upper", "Fore"))
ARM = {"PorchLight": ("Upper", "Fore"), "Cradle": ("Upper", "Mid", "Fore"), "Undertow": LEG, "Clatter": LEG, "WidowFig": ("1", "2", "3", "4")}.get(WHO, ("Upper", "Fore", "Hand") if WHO in STONE else LEG)
TWO_LEGS = {"head": ["Head"], "neck": ["Neck"], "torso": ["Body", "Spine2", "Chest"], "front left leg": ["ArmL"], "front right leg": ["ArmR"], "rear left leg": ["L"], "rear right leg": ["R"]}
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
    "Spider": {"head": ["JawL", "JawR"], "neck": [], "torso": ["Front", "Belly"], "front left leg": ["Leg1L", "Leg2L"], "front right leg": ["Leg1R", "Leg2R"], "rear left leg": ["Leg3L", "Leg4L"], "rear right leg": ["Leg3R", "Leg4R"]},
    "Mimic": {"head": ["Lid"], "neck": [], "torso": ["Root"], "front left leg": ["LegFL"], "front right leg": ["LegFR"], "rear left leg": ["LegBL"], "rear right leg": ["LegBR"]},
    "Slime": {"head": [], "neck": [], "torso": ["Body"], "front left leg": [], "front right leg": [], "rear left leg": [], "rear right leg": []},      # one lump: `LUMP`
    # On two legs, so its arms stand for the front ones.
    "Leech": {"head": ["Head"], "neck": ["Neck"], "torso": ["Hips", "Belly", "Chest"], "front left leg": ["ArmL"], "front right leg": ["ArmR"], "rear left leg": ["LegL"], "rear right leg": ["LegR"]},
    "Troll": TWO_LEGS, "Lich": TWO_LEGS, "Dead": TWO_LEGS, "Wraith": {**TWO_LEGS, "rear left leg": [], "rear right leg": []},
}[KIN]
# A slime has no bones to measure: (half as wide, how high) standing and run out on the floor.
LUMP = {"SlimeCube": ((0.95, 1.90), (1.35, 0.14)), "SlimeOoze": ((0.95, 1.15), (1.35, 0.12)), "SlimeTar": ((0.62, 1.70), (0.95, 0.12))}.get(WHO)
WIDE = {"Undertow": {"Body": 0.33}, "Onlooker": {"Body": 0.52, "Eye": 0.20, "Jaw": 0.24}, "Mimic": {"Root": 0.34, "Lid": 0.24}, "Leech": {"Head": 0.12, "Neck": 0.06}, "Huntsman": {"Belly": 0.24, "Front": 0.22}, "Widow": {"Belly": 0.40, "Front": 0.20}, "Troll": {"Head": 0.24}, "Lich": {"Body": 0.17, "Spine2": 0.16, "Chest": 0.19, "Neck": 0.07, "Head": 0.13}, "Wraith": {"Body": 0.20, "Spine2": 0.17, "Chest": 0.20, "Neck": 0.08, "Head": 0.16},
        "Dead": {"Body": 0.15, "Spine2": 0.13, "Chest": 0.18, "Neck": 0.06, "Head": 0.13}, "Pale": {"Belly": 0.26, "Front": 0.22}}
WIDE = WIDE.get(WHO, WIDE.get(KIN, {}))  # where a bone's own girth says too little


CLIPS = acts.clips(RIG)


def ours(p):
    """A place as the sim has it: ahead, to its left, up (the movements face along x)."""
    return [round(float(q), 3) + 0.0 for q in p]


def pose(clip, seconds):
    f = min(round(seconds * glb.FPS), len(MOVES[clip + "_G"]) - 1)
    return MOVES[clip + "_G"][f].astype(float), MOVES[clip + "_J"][f].astype(float)


def shapes(G, J, low=1.0, size=1.0):
    out = []
    if LUMP:                                                     # as many upright ones as fill it, or flat ones once it has run out
        wide, high = LUMP[0 if J[:, 2].max() > 0.5 * LUMP[0][1] else 1]
        r = min(0.45 * wide, 0.5 * high)
        for x, y in ((0, 0), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            x, y = x * (wide - r) * 0.85, y * (wide - r) * 0.85
            out.append({"part": "torso", "capsule": [round(float(q) * size, 3) for q in (x, y, r, x, y, max(r, high * low - r), r)]})
        return out
    for part, bones in PARTS.items():
        for b in bones:
            chain = [b] if b in RIG.at else [f"{b}_{q}" for q in (ARM if part.startswith("front") else LEG)]
            for name in chain:
                i = RIG.at[name]
                a, z = J[i], J[i] + G[i] @ (RIG.tail[i] - RIG.head[i])
                r = float(RIG.size[i].mean())
                if name == "Head" and WHO == "PorchLight":                               # the whole lantern, not its bone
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
    if HELD:
        k = np.array(HELD, float)
        q = acts.key(seconds, *((a[0], a[1:]) for a in k))
        return np.array((-q[1], q[0], q[2]))
    if KIN == "Spider":                                          # between the four legs that hold them
        p = np.mean([J[RIG.at[f"Leg{n}{s}_Hand"]] for n in (1, 2) for s in "LR"], 0)
        return p + (0, 0, 0.30)
    hands = np.mean([J[RIG.at[f"Arm{s}_Hand"]] + G[RIG.at[f"Arm{s}_Hand"]] @ (RIG.under[f"Arm{s}"] * (1, 1, 0) + (0, 0, RIG.head[RIG.at[f"Arm{s}_Hand"]][2] - 0.10) - RIG.head[RIG.at[f"Arm{s}_Hand"]]) for s in "LR"], 0)
    bed = at("Body", np.array((0, -0.42, 0.30)))
    k = float(np.clip((seconds - 1.38) / 0.45, 0, 1))
    k = k * k * (3 - 2 * k)
    return hands * (1 - k) + bed * k


def grab(size=1.0):
    ends = len(MOVES["AttackGrab_G"]) / glb.FPS
    shuts, lets, end = (round(GRIP["shuts"] * STEPS), round(GRIP["lets"] * STEPS), round(ends * STEPS))
    track = []
    for s in list(range(0, end, 2)) + [end]:
        track += [s] + ours(grip(s / STEPS) * size)
    return {"closeStep": shuts, "flingStep": lets, "endStep": end, "track": track}


def eyes(size):
    """Where each eye that hurts is, for the sim (`gaze.eyes`), and which bone it is, for the drawing. The highest comes first: it is the one it sees with."""
    G, J = pose("Idle", 0.0)
    at = sorted(((RIG.names[i], J[i] + G[i] @ (RIG.tail[i] - RIG.head[i])) for i in range(len(RIG.names)) if RIG.names[i].endswith("_Eye")), key=lambda q: -q[1][2])
    return [n for n, _ in at], [q for _, p in at for q in ours(p * size)]


LETS_GO = ("ArmL_Hand",)                                         # a lich's rays come out of its open hand, 0.52 s into Gaze


def hands():
    """Where those are as they let go, for the sim (`gaze.eyes`)."""
    G, J = pose("Gaze", 0.55)
    return [q for b in LETS_GO for q in ours(J[RIG.at[b]] + G[RIG.at[b]] @ (RIG.tail[RIG.at[b]] - RIG.head[RIG.at[b]]) * 1.4)]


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
    return CLIPS[clip][2] if len(CLIPS.get(clip, ())) > 2 else 0.0


# What is heard at which moment of a movement, and where on the body. Its cries (idle, hurt, effort, death) are the def's.
SOUNDS = {
    "PorchLight": [("Call", 0.62, "Knock", "Chest2"), ("Call", 0.92, "Knock", "Chest2"), ("Call", 1.22, "Knock", "Chest2"), ("Roar", 0.25, "Roar", "Head"),
                   ("Attack", 0.02, "Out", "Head"), ("AttackL", 0.02, "Out", "Head"), ("AttackBite", 0.02, "Out", "Head"), ("AttackGrab", 0.02, "Out", "Head"), ("AttackGrab", 0.48, "Shut", "Head")],
    "Cradle": [("Roar", 0.15, "Roar", "Body"), ("AttackGrab", 1.40, "Shut", "Body")],
    "Undertow": [("Roar", 0.02, "Roar", "Body"), ("AttackBite", 0.34, "Slap", "Crown"), ("AttackGrab", 1.12, "Dunk", "FrontR_Hand")],
    "Clatter": [("Roar", 0.22, "Rattle", "Body"), ("Attack", 0.16, "Snap", "Jaw"), ("AttackL", 0.15, "Rake", "FrontL_Hand"), ("AttackBite", 0.12, "Whip", "Tail8"), ("Leap", 0.0, "Leap", "Body")],
    "WidowFig": [("Roar", 0.05, "Roar", "Trunk1"), ("Attack", 0.14, "Swing", "ArmL_4"), ("AttackL", 0.14, "Swing", "ArmR_4"), ("AttackBite", 0.24, "Swing", "Crown"), ("AttackBite", 0.46, "Slam", "Body"), ("Death", 0.10, "Crack", "Trunk1"), ("Death", 1.10, "Slam", "Trunk2")],
    "Onlooker": [("Attack", 0.31, "Bite", "Jaw"), ("Roar", 0.20, "Roar", "Body"), ("Call", 0.25, "Call", "Body")],
    "Gutterfiend": [("Roar", 0.02, "Roar", "Head"), ("Attack", strike("Attack") - 0.16, "Swing", "ArmL_Hand"), ("AttackL", strike("AttackL") - 0.16, "Swing", "ArmR_Hand"), ("AttackBite", 0.16, "Slam", "Head"), ("AttackWings", 0.12, "Flap", "WingL_1"), ("AttackWings", 0.30, "Slam", "WingR_1"),
                    ("Charge", 0.10, "Flap", "WingL_1"), ("Charge", 0.92, "Slam", "Body"), ("Dive", 0.42, "Flap", "WingL_1"), ("TakeOff", 0.26, "Flap", "WingL_1"), ("Land", 0.17, "Flap", "WingR_1"), ("Land", 0.50, "Step", "L_Hand"), ("Land", 0.56, "Step", "R_Hand"),
                    # At the start of every stroke down (acts_wing.py FLIGHTS).
                    *(("Fly", t, "Flap", "WingL_1") for t in (0.08, 0.82, 1.52, 2.28)), *(("Hover", t, "Flap", "WingR_1") for t in (0.06, 0.68, 1.28))],
    "Spider": [("Attack", 0.14, "Bite", "JawL"), ("AttackL", 0.14, "Rake", "Leg1L_Hand"), ("AttackBite", 0.10, "Leap", "Front"), ("AttackBite", 0.36, "Bite", "JawL"), ("AttackGrab", 0.40, "Rake", "Front"), ("AttackGrab", 0.86, "Bite", "JawL"), ("AttackGrab", 1.52, "Bite", "JawR"),
               ("AttackGrab", 2.14, "Bite", "JawL"), ("Roar", 0.10, "Roar", "Front"), ("Death", 0.40, "Curl", "Front")],
    "Mimic": [("Spring", 0.02, "Spring", "Root"), ("Attack", 0.18, "Snap", "Lid"), ("AttackL", 0.10, "Lash", "Tongue6"), ("AttackBite", 0.36, "Slam", "Root"), ("AttackGrab", 0.24, "Lash", "Tongue6"), ("AttackGrab", 1.20, "Chew", "Lid"), ("AttackGrab", 1.66, "Chew", "Lid"),
              ("AttackGrab", 2.12, "Chew", "Lid"), ("AttackGrab", 2.70, "Spit", "Lid"), ("Roar", 0.15, "Roar", "Lid"), ("Death", 0.60, "Slam", "Root")],
    "Slime": [("Attack", 0.38, "Slap", "Body"), ("AttackL", 0.12, "Lash", "Body"), ("AttackBite", 0.20, "Lash", "Body"), ("AttackBite", 0.46, "Slap", "Body"), ("AttackGrab", 0.52, "Gulp", "Body"), ("AttackGrab", 1.60, "Churn", "Body"), ("AttackGrab", 2.88, "Spit", "Body"),
              ("Roar", 0.15, "Roar", "Body"), ("Walk", 0.40, "Ooze", "Body"), ("Gallop", 0.20, "Ooze", "Body")],
    "Leech": [("Attack", 0.22, "Swing", "ArmR_Hand"), ("AttackL", 0.05, "Draw", "Head"), ("AttackL", 0.58, "Blast", "Head"), ("AttackBite", 0.28, "Whip", "Head"), ("AttackGrab", 0.30, "Swing", "Chest"), ("AttackGrab", 0.95, "Latch", "Head"), ("AttackGrab", 1.45, "Drink", "Head"),
              ("AttackGrab", 2.05, "Drink", "Head"), ("Roar", 0.10, "Draw", "Head"), ("Roar", 0.80, "Roar", "Head"), ("Death", 0.70, "Cloth", "Hips")],
    "Troll": [("Attack", 0.22, "Swing", "ArmR_Hand"), ("AttackL", 0.22, "Swing", "ArmL_Hand"), ("AttackBite", 0.30, "Swing", "ArmR_Hand"), ("AttackBite", 0.52, "Slam", "ArmR_Hand"), ("AttackGrab", 0.28, "Swing", "ArmR_Hand"), ("AttackGrab", 1.18, "Roar", "Jaw"), ("AttackGrab", 2.16, "Swing", "ArmR_Hand"),
              ("Idle", 6.6, "Sniff", "Nose"), ("Roar", 0.35, "Roar", "Jaw"), ("Death", 0.80, "Knees", "Body"), ("Death", 1.84, "Slam", "Chest")],
    "Lich": [("Attack", 0.26, "Swing", "ArmR_Hand"), ("AttackL", 0.10, "Draw", "ArmL_Hand"), ("AttackL", 0.51, "Bolt", "ArmL_Hand"), ("Gaze", 0.10, "Draw", "ArmL_Hand"), ("Gaze", 0.51, "Bolt", "ArmL_Hand"), ("Raise", 0.20, "Draw", "ArmR_Hand"), ("Raise", 1.43, "Call", "ArmR_Hand"), ("Roar", 0.12, "Laugh", "Jaw"), ("Death", 0.45, "Clatter", "Chest"), ("Death", 0.80, "Cloth", "Body")],
    "Wraith": [("Idle", 2.45, "Turn", "Head"), ("Attack", 0.12, "Rush", "Chest"), ("Attack", 0.25, "Rake", "ArmR_Hand"), ("AttackL", 0.12, "Rush", "Chest"), ("AttackL", 0.25, "Rake", "ArmL_Hand"), ("AttackBite", 0.26, "Rush", "Chest"), ("AttackBite", 0.45, "Shut", "ArmL_Hand"), ("Roar", 0.30, "Wail", "Head"),
               ("Walk", 0.6, "Cloth", "Body"), ("Gallop", 0.3, "Rush", "Body"), ("Death", 0.10, "Wail", "Head"), ("Death", 1.10, "Cloth", "Body")],
    "Dead": [("Attack", {"Skeleton": 0.20, "DeadGuard": 0.24, "DeadKnight": 0.38}.get(WHO, 0), "Swing", "ArmR_Hand"), ("AttackL", {"Skeleton": 0.30, "DeadGuard": 0.33, "DeadKnight": 0.38}.get(WHO, 0), "Swing", "ArmR_Hand"),
             ("AttackBite", {"Skeleton": 0.26, "DeadGuard": 0.24, "DeadKnight": 0.60}.get(WHO, 0), "Swing", "ArmR_Hand"), ("Roar", 0.20, "Rattle", "Jaw"), ("Spring", 0.10, "Rise", "Chest"), ("Death", 0.55, "Clatter", "Chest"), ("Death", 0.92, "Clatter", "Body")],
}.get(KIN) or [("Roar", 0.02, "Roar", "Trunk2" if WHO == "OldGrowth" else "Chest"), ("Attack", strike("Attack") - 0.16, "Swing", "ArmL_Hand"), ("AttackL", strike("AttackL") - 0.14, "Swing", "ArmR_Hand"),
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
    return [{"role": role, "t": round(t, 3), "cue": f"{KIN}_{cue}", "bone": bone} for role, t, cue, bone in heard]


# How the game sees into a slime (JellyArt.h): the light a metre of it keeps, what its edge hides, how it bends what is behind.
JELLY = {"SlimeCube": {"take": 0.7, "cloud": 0.10, "bend": 1.06}, "SlimeOoze": {"take": 2.6, "cloud": 0.35, "bend": 1.08}}


def art():
    pace = {str(n): float(p) for n, p in zip(MOVES["names"], MOVES["paces"])}
    legs = []
    for leg in RIG.legs:
        chain = RIG.limbs[leg]
        t = RIG.under[leg] - RIG.head[RIG.at[chain[-1]]]
        legs.append({"bones": chain, "tip": [round(float(q), 4) for q in (-t[1], t[0], t[2])], "fingers": [[RIG.names[a], RIG.names[b]] for a, b, _ in RIG.fingers[leg]]})
    # A recorded walk keeps its own steps; one that takes off and lands does it when the sim leaves the ground and comes down to it.
    own = {**({"steps": "own"} if "Walk" in RIG.rules.get("moves", {}) else {}), **({"leaves": 0.40, "touches": 0.50} if "TakeOff" in CLIPS else {})}
    clips = {k: k for k in CLIPS}
    clips.update({"Walk": "Walk", "Gallop": "Run"})
    strikes = {k: round(v[2], 3) for k, v in CLIPS.items() if len(v) > 2}
    entry = {"model": MODEL, "file": f"assets/raw/codex/{MODEL}/{MODEL}.glb", "credit": "ours (modelled, painted and moved by rule: tools/monsters)", "licence": "ours", "shareable": True,
             "clips": clips, "strikeAt": strikes, "strikes": list(strikes), "yaw": -90, "walkCm": round(pace["Walk"] * 100, 1), "gallopCm": round(pace["Run"] * 100, 1),
             "sounds": sounds(),
             **({"mouth": {"head": GRIP["bone"], "jaw": GRIP["bone"], "turn": GRIP["turn"], "tip": 0}} if GRIP else {}),
             **({"lamp": {"bone": "Bulb", "colour": [1.0, 0.62, 0.27], "candela": 26, "reachM": 16}} if WHO == "PorchLight" else {}),
             **({"lamp": LAMP[WHO]} if WHO in LAMP and COAT != "wreck" else {}), **({"live": LIVE[WHO]} if WHO in LIVE else {}),
             **({"jelly": JELLY[WHO]} if WHO in JELLY else {}),
             **({"gaze": {"eyes": eyes(1.0)[0], "great": "Eye"}} if WHO == "Onlooker" else {}),
             **({"gaze": {"eyes": list(LETS_GO), "hands": True}} if WHO == "Lich" else {}),
             **({"drool": {"rest": 0.5, **json.load(open(f"{FOLDER}/Drool.json"))}} if os.path.exists(f"{FOLDER}/Drool.json") else {}),
             **({"marks": {"sheet": MODEL + COAT.capitalize() if WHO in STONE else MODEL, **MARKS[WHO]}} if WHO in MARKS else {}),
             "rig": {"legs": legs, "gait": RIG.rules["gait"], "carry": {**RIG.rules["carry"], **own}, "sever": RIG.rules["sever"]}}
    path = os.path.join(ROOT, "assets/animal_art.json")
    line_in(path, '"imports": [', f'{{"model": "{MODEL}", "file"', "    " + json.dumps(entry))
    for coat in COATS:
        named = MODEL + coat.capitalize()
        line_in(path, '"imports": [', f'{{"model": "{named}", "file"', "    " + json.dumps({**entry, "model": named, "file": f"assets/raw/codex/{named}/{named}.glb", **({"marks": {**entry["marks"], "sheet": named}} if WHO in STONE and WHO in MARKS else {})}))
    for thing, size in SIZES.items():
        more = f', "variants": {json.dumps([MODEL + c.capitalize() for c in COATS])}' if COATS else ""
        more += f', "vary": {json.dumps(VARY[thing])}' if thing in VARY else ""
        line_in(path, '"defs": [', f'{{"def": "{thing}"', f'    {{"def": "{thing}", "model": "{MODEL}", "scale": {size}{more}}}')

    path = os.path.join(ROOT, "data/defs/Hitboxes/MonsterHitboxes.json")
    have = [d for d in (json.load(open(path)) if os.path.exists(path) else []) if d["defName"] not in [q + "Hitboxes" for q in SIZES]] + [hitboxes(q, k) for q, k in SIZES.items()]
    have.sort(key=lambda d: d["defName"])
    open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d) for d in have) + "\n]\n")

    listed(MODEL, COATS)
    for path in glob.glob(os.path.join(ROOT, "data/defs/Things/Monsters*.json")) if GRIP else ():
        things = json.load(open(path))
        mine = [d for d in things if d["defName"] in SIZES and "grab" in d]
        for d in mine:
            d["grab"].update(grab(SIZES[d["defName"]]))
        if mine:
            open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d, ensure_ascii=False) for d in things) + "\n]\n")

    path = os.path.join(ROOT, "data/defs/Things/MonstersFloat.json")
    if WHO == "Onlooker" and os.path.exists(path):
        things = json.load(open(path))
        for d in things:
            d["gaze"]["eyes"] = eyes(SIZES[d["defName"]])[1]
        open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d, ensure_ascii=False) for d in things) + "\n]\n")


    path = os.path.join(ROOT, "data/defs/Things/MonstersUndead.json")
    if WHO == "Lich" and os.path.exists(path):
        things = json.load(open(path))
        for d in things:
            if "gaze" in d:
                d["gaze"]["eyes"] = hands()
        open(path, "w").write("[\n" + ",\n".join(" " + json.dumps(d, ensure_ascii=False) for d in things) + "\n]\n")


if "--only-art" not in sys.argv:
    os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
    if COAT:                                                     # its own colours over the sheets all of them share
        with tempfile.TemporaryDirectory() as own:
            for file in glob.glob(f"{FOLDER}/T_{WHO}_[SH]*_*.png"):
                what = os.path.basename(file).split("_", 2)[2]
                mine = f"{FOLDER}/T_{WHO}_{COAT}_{what}"
                os.symlink(os.path.abspath(mine if os.path.exists(mine) else file), f"{own}/T_{WHO}_{what}")
            glb.write(OUT, MODEL + COAT.capitalize(), f"{own}/T_{WHO}", MODEL + COAT.capitalize(), RIG, MOVES, GLOW, WHO in STONE, int(WHO in HARD_MARKS))
    else:
        glb.write(OUT, MODEL, f"{FOLDER}/T_{WHO}", MODEL, RIG, MOVES, GLOW, WHO in STONE, int(WHO in HARD_MARKS))
if "--art" in sys.argv or "--only-art" in sys.argv:
    art()
if GRIP:
    g = grab()
    print(WHO, {k: v for k, v in g.items() if k != "track"}, "shuts at", [round(q, 2) for q in ours(grip(GRIP["shuts"]))], "ends at", g["track"][-3:])
