#!/usr/bin/env python3
"""Vehicle workshop (sneed 2026-12-13): the cell-by-cell layout of the pre-made structure.

Writes tools/workshop/layout.json, read by
  - Codex Astra (tools/codex_assets/astra/WS_*.md) to assemble the whole building in Blender for its previews, and
  - tools/workshop/make_preset.py, which turns it into the game's defs and the preset blueprint.

Frame ("spec" frame, the drawings'): cell (i, j), i = 0..19 west to east, j = 0..15 front (the big roller door) to
rear. Level 0 is the ground, 1 and 2 the +3 m and +6 m decks, 3 the roof (on top of the level 2 walls, z = 9 m).
Blender: cell centre at x = i + 0.5 - 10, y = j + 0.5 - 8, z = 3 * level; the building's front faces Blender -Y.
"face" is where the piece's own local -Y (its front / outside) points: S (-Y, the front), N (+Y), W (-X), E (+X).
"""
import json
import os

W, D, LEVELS = 20, 16, 3
ROT = {"S": 0, "E": 90, "N": 180, "W": -90}   # Blender rotation about +Z that turns local -Y to that side

out = []


def put(piece, i, j, level, face="S", kind="wall"):
    out.append({"piece": piece, "i": i, "j": j, "level": level, "face": face, "kind": kind})


def plain(i, j, face):
    # A steel column every 4th cell inside, rust/wet variant scattered, the rest clean-ish.
    if (i + j) % 4 == 0:
        return "WS_W_Plain_C"
    return "WS_W_Plain_B" if (i * 7 + j * 3) % 5 in (1, 3) else "WS_W_Plain_A"


MAIN_DOOR = range(8, 18)            # D1, 10 m wide, front wall
SIDE_DOORS = [2, 3, 4, 6, 7, 8]     # D2 (j 2-4), D3 (j 6-8), left wall (one cell back from the spec so jambs fit)
FRONT_LOUVRES = {(6, 1), (2, 2)}    # V4, V5 moved onto whole cells
LEFT_LOUVRES = {1, 2, 4, 5, 7, 8}   # V1-V3 pairs, level 1
PERSON_DOOR_I = 3                   # D4
PIPES_I = 4                         # E1, front wall, all three levels
DIVIDER_I = 5                       # interior divider (spec centred on x = 6; moved onto one whole cell)
DIVIDER_DOOR_J = 8                  # D5

for lv in range(LEVELS):
    # corners
    put("WS_W_Corner", 0, 0, lv, "S")
    put("WS_W_Corner", W - 1, 0, lv, "E")
    put("WS_W_Corner", W - 1, D - 1, lv, "N")
    put("WS_W_Corner", 0, D - 1, lv, "W")
    # front wall (j = 0), outside faces S
    for i in range(1, W - 1):
        if i == DIVIDER_I:
            put("WS_W_Tee", i, 0, lv, "S")
        elif i in MAIN_DOOR:
            put({0: "WS_D_RollerBay", 1: "WS_W_RollerUpper", 2: "WS_W_RollerHeader"}[lv], i, 0, lv, "S",
                "door" if lv == 0 else "wall")
        elif i == MAIN_DOOR.start - 1:
            put("WS_W_Jamb" if lv < 2 else plain(i, 0, "S"), i, 0, lv, "S")
        elif i == MAIN_DOOR.stop:
            put("WS_W_Jamb" if lv < 2 else plain(i, 0, "S"), i, 0, lv, "S")
        elif i == PERSON_DOOR_I and lv == 0:
            put("WS_D_Person", i, 0, lv, "S", "door")
        elif i == PIPES_I:
            put("WS_W_Pipes_L%d" % lv, i, 0, lv, "S")
        elif (i, lv) in FRONT_LOUVRES:
            put("WS_W_Louvre", i, 0, lv, "S")
        else:
            put(plain(i, 0, "S"), i, 0, lv, "S")
    # rear wall (j = 15), outside faces N
    for i in range(1, W - 1):
        if i in (DIVIDER_I, 15):
            put("WS_W_Tee", i, D - 1, lv, "N")       # divider; office west wall (levels 1, 2)
            if i == 15 and lv == 0:
                out[-1]["piece"] = plain(i, D - 1, "N")
        else:
            put(plain(i, D - 1, "N"), i, D - 1, lv, "N")
    # left wall (i = 0), outside faces W; front side door D2 j 1-3, rear D3 j 5-7
    for j in range(1, D - 1):
        if lv == 0 and j in SIDE_DOORS:
            put("WS_D_RollerSmall", 0, j, lv, "W", "door")
        elif lv == 0 and j in (1, 5, 9):
            put("WS_W_Jamb", 0, j, lv, "W")
        elif lv == 1 and j in LEFT_LOUVRES:
            put("WS_W_Louvre", 0, j, lv, "W")
        else:
            put(plain(0, j, "W"), 0, j, lv, "W")
    # right wall (i = 19), outside faces E; tee where the office front wall meets it (levels 1, 2)
    for j in range(1, D - 1):
        if j == 12 and lv > 0:
            put("WS_W_Tee", W - 1, j, lv, "E")
        else:
            put(plain(W - 1, j, "E"), W - 1, j, lv, "E")
    # divider (i = 5), both faces inside; its "front" faces the small bay (W)
    for j in range(1, D - 1):
        if lv == 0 and j == DIVIDER_DOOR_J:
            put("WS_D_PersonInterior", DIVIDER_I, j, lv, "W", "door")
        else:
            put("WS_W_Divider_B" if (j + lv) % 3 == 0 else "WS_W_Divider_A", DIVIDER_I, j, lv, "W")

# Decks on levels 1 and 2: west walkway (i 6), east walkway (i 18), rear deck (j 12-14), office/booth.
STAIR1 = [(8, 12), (9, 12), (10, 12)]   # level 0 flight, climbs east: foot (7,12) L0 -> head (11,12) L1
STAIR2 = [(8, 13), (9, 13), (10, 13)]   # level 1 flight, climbs west: foot (11,13) L1 -> head (7,13) L2
OFFICE_WALLS = [(15, 12), (16, 12), (17, 12), (18, 12), (15, 13), (15, 14)]
OFFICE_FLOOR = [(i, j) for i in (16, 17, 18) for j in (13, 14)]
for lv in (1, 2):
    deck = set()
    for j in range(1, 12):
        deck.add((6, j))
        deck.add((18, j))
    for i in range(6, 19):
        for j in range(12, 15):
            deck.add((i, j))
    for c in sorted(deck):
        if lv == 1 and c in STAIR1:
            continue          # stairwell over the level 0 flight
        if lv == 2 and c in STAIR2:
            continue          # stairwell over the level 1 flight
        if c in OFFICE_FLOOR:
            put("WS_F_DeckPlate", c[0], c[1], lv, "S", "floor")
        elif c in OFFICE_WALLS:
            put("WS_F_WallBase", c[0], c[1], lv, "S", "floor")
        else:
            put("WS_F_DeckGrate", c[0], c[1], lv, "S", "floor")
    # office (level 1) / crane booth (level 2) walls
    put("WS_W_Corner", 15, 12, lv, "S")
    put("WS_W_OfficeGlazed", 16, 12, lv, "S")
    put("WS_W_OfficeGlazed", 17, 12, lv, "S")
    put("WS_D_Office", 18, 12, lv, "S", "door")
    put("WS_W_Divider_A", 15, 13, lv, "W")
    put("WS_W_Divider_B", 15, 14, lv, "W")
    put("WS_P_Desk", 17, 14, lv, "S", "prop")     # 2 x 1, cells 16-17 x 14 (footprint centre between them)
# The roof's middle column (12, 12): the bay is 13 m clear, and a roof reaches 6 cells from a wall below it, so one steel
# column stands at the back of the bay through all three levels and holds the roof's middle (and the rear deck).
for lv in range(LEVELS):
    put("WS_W_Plain_C", 12, 12, lv, "S")
# Under every upper wall a hidden floor (the game needs a floor under anything built upstairs).
for e in list(out):
    if e["kind"] in ("wall", "door") and e["level"] > 0 and not (6 <= e["i"] <= 18 and 12 <= e["j"] <= 14):
        put("WS_F_WallBase", e["i"], e["j"], e["level"], "S", "floor")

# Roof (level 3): every cell; skylights K1 (i 8-10, j 3-10), K2 (i 15-17, j 3-10); a lamp-hung panel in a grid.
for i in range(W):
    for j in range(D):
        if (8 <= i <= 10 or 15 <= i <= 17) and 3 <= j <= 10:
            p = "WS_F_Skylight"
        elif 6 <= i <= 18 and 1 <= j <= 11 and i % 3 == 0 and j % 3 == 2:
            p = "WS_F_RoofLamp"
        elif 1 <= i <= 4 and j % 4 == 2 and i in (2, 3):
            p = "WS_F_RoofLamp"
        else:
            p = "WS_F_Roof"
        put(p, i, j, 3, "S", "floor")

# Stairs (1 x 3 along X): "face" = the way the flight climbs (its local -Y).
put("WS_Stairs", 9, 12, 0, "E", "stairs")
put("WS_Stairs", 9, 13, 1, "W", "stairs")

# Ground props (level 0)
put("WS_P_Forge", 6, 1, 0, "S", "prop")
for (i, face) in ((8, "E"), (11, "W"), (14, "E"), (17, "W")):
    put("WS_P_LiftPost", i, 7, 0, face, "prop")          # arms reach towards the pit between the posts
for i in range(1, 5):
    put("WS_P_PartsRack", i, 14, 0, "S", "prop")          # R1
for i in (12, 13, 14):
    put("WS_P_PartsRack", i, 14, 0, "S", "prop")          # R2 (under the rear deck)
for j in (9, 10, 11):
    put("WS_P_PartsRack", 18, j, 0, "W", "prop")          # R3
for j in (2, 3, 4, 5):
    put("WS_P_ToolBench", 18, j, 0, "W", "prop")          # T1
for j in (11, 12, 13):
    put("WS_P_Workbench", 4, j, 0, "W", "prop")           # B1 against the divider
for i in (15, 16, 17):
    put("WS_P_Workbench", i, 14, 0, "S", "prop")          # B2 under the office
put("WS_P_FuelCage", 2, 12, 0, "S", "prop")               # 2 x 2, cells 1-2 x 11-12 (centre on the shared corner)
put("WS_P_Crane", 6, 7, 2, "S", "prop")                   # sits on the west walkway, spans east over the bay

# Roof props (level 3)
for j in (3, 4, 5, 6):
    put("WS_P_SolarRow", 2, j, 3, "S", "prop")            # 2 x 1 rows: cells 1-2 and 3-4
    put("WS_P_SolarRow", 4, j, 3, "S", "prop")
for j in (8, 9, 10):
    put("WS_P_SolarRow", 2, j, 3, "S", "prop")
    put("WS_P_SolarRow", 4, j, 3, "S", "prop")
put("WS_P_Dish", 6, 13, 3, "S", "prop")
put("WS_P_Mast", 1, 13, 3, "S", "prop")
put("WS_P_Mast", 18, 14, 3, "S", "prop")
for i in (9, 11, 13):
    put("WS_P_Fan", i, 13, 3, "S", "prop")
put("WS_P_Tank", 16, 13, 3, "S", "prop")
put("WS_P_Tank", 18, 13, 3, "S", "prop")
put("WS_P_Hvac", 16, 2, 3, "S", "prop")                   # 3 x 2, cells 15-17 x 1-2
put("WS_P_Manifold", 7, 2, 3, "S", "prop")
for i in range(8, 15):
    put("WS_P_PipeRun", i, 1, 3, "S", "prop")
put("WS_P_Crate", 4, 12, 3, "S", "prop")

# Footprints in cells (x along the piece's own X, y along its own Y) and where the footprint centre sits relative to
# the listed cell's centre, for pieces bigger than one cell. The listed cell is the footprint's max-x/max-y corner cell
# for even sizes (so the centre is half a cell back towards -x / -y in the spec frame).
SIZES = {"WS_Stairs": [1, 3], "WS_P_FuelCage": [2, 2], "WS_P_Desk": [2, 1], "WS_P_SolarRow": [2, 1],
         "WS_P_Dish": [2, 2], "WS_P_Fan": [2, 2], "WS_P_Tank": [2, 2], "WS_P_Hvac": [3, 2], "WS_P_Manifold": [2, 2],
         "WS_P_Crate": [2, 1]}

for e in out:
    sx, sy = SIZES.get(e["piece"], [1, 1])
    if e["face"] in ("E", "W"):
        sx, sy = sy, sx
    cx = e["i"] + 0.5 - (0.5 if sx % 2 == 0 else 0.0)
    cy = e["j"] + 0.5 - (0.5 if sy % 2 == 0 else 0.0)
    e["size"] = SIZES.get(e["piece"], [1, 1])
    e["blender"] = {"x": round(cx - W / 2, 3), "y": round(cy - D / 2, 3), "z": 3.0 * e["level"], "rotZ": ROT[e["face"]]}

# One piece per cell and level (floors are their own layer).
seen = {}
for e in out:
    layer = "floor" if e["kind"] == "floor" else "thing"
    key = (e["i"], e["j"], e["level"], layer)
    if key in seen and e["piece"] != "WS_P_SolarRow":
        raise SystemExit("two pieces in one cell: %s and %s" % (seen[key], e))
    seen[key] = e

pieces = sorted({e["piece"] for e in out})
doc = {"comment": __doc__.strip().splitlines()[0], "frame": "spec cells i 0-19 (W->E), j 0-15 (front->rear); "
       "Blender x = i + 0.5 - 10, y = j + 0.5 - 8, z = 3 * level, front = -Y", "cellsX": W, "cellsY": D,
       "pieces": pieces, "count": len(out), "instances": out}
path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "layout.json")
with open(path, "w") as f:
    json.dump(doc, f, indent=0)
print(len(out), "instances,", len(pieces), "pieces:", " ".join(pieces))
