#!/usr/bin/env python3
"""Star port (sneed 2026-12-15): the cell-by-cell layout of the pre-made structure (docs/design/star-port.md).

Writes tools/starport/layout.json, read by
  - Codex Astra (tools/codex_assets/astra/starport/SP_Kit.md) to assemble the whole port in Blender for its previews, and
  - tools/starport/make_preset.py, which turns it into the game's defs and the preset blueprint.

Frame: cell (i, j), i = 0..24 west to east, j = 0..17 front (south) to rear (north). Level 0 is the ground, level 1 the
control building's roof (on its 3 m walls). Blender: cell centre at x = i + 0.5 - 12.5, y = j + 0.5 - 9, z = 3 * level;
the port's front faces Blender -Y. "face" is where the piece's own local -Y (its front / outside) points: S, N, W, E.

The landing pad is 16 x 16 m (cells i 1..16, j 1..16) of 2 x 2 m slabs: the game's biggest flyers are the Heron
helicopter (14.6 m rotor, 13 m long) and the Kestrel gunship (13.5 x 11.5 m), so sneed's 12 x 12 m pad would not take
them. Its markings (a broken ring and a cross, after sneed's picture) are 4-fold symmetric about the pad's middle, so a
slab and its three turned copies are one piece: the north-east quarter's slabs are the pieces, the others turn them.
"""
import json
import math
import os

W, D = 25, 18
ROT = {"S": 0, "E": 90, "N": 180, "W": -90}   # Blender rotation about +Z that turns local -Y to that side
FACE_OF_TURNS = {0: "S", 1: "E", 2: "N", 3: "W"}

# The pad's markings, in metres from the pad's middle (Blender axes). Astra cuts each slab's share out of these.
MARKINGS = {
    "ring": {"radius": 6.0, "width": 0.40, "arcs": [[13, 77], [103, 167], [193, 257], [283, 347]],
             "note": "four arcs of one ring, degrees anticlockwise from +X; the gaps sit on the pad's axes"},
    "cross": {"inner": 0.55, "outer": 2.35, "width": 0.30, "note": "four bars on the +-X and +-Y axes, from inner to outer"},
    "edge": {"width": 0.25, "lightsEvery": 2.0, "note": "a steel edge angle round the pad's outer rim, an amber inset light "
                                                          "in it at the middle of every slab's outer side"},
}
PAD_I0, PAD_J0, PAD_SLABS = 1, 1, 8          # slabs (si, sj) 0..7, cells i = 1 + 2 si .. 2 + 2 si
PAD_MID = (PAD_I0 + PAD_SLABS, PAD_J0 + PAD_SLABS)   # the pad's middle in cells: (9, 9)

out = []


def put(piece, i, j, level, face="S", kind="wall"):
    out.append({"piece": piece, "i": i, "j": j, "level": level, "face": face, "kind": kind})


def slab_features(a, b):
    """What crosses the north-east quarter's slab (a, b) (a, b = 0..3 out from the middle): its x 2a..2a+2, y 2b..2b+2."""
    x0, x1, y0, y1 = 2 * a, 2 * a + 2, 2 * b, 2 * b + 2
    feats = []
    ring = MARKINGS["ring"]
    hit = False
    for k in range(400):
        t = math.radians(13 + 64 * k / 399)
        for r in (ring["radius"] - ring["width"] / 2, ring["radius"] + ring["width"] / 2):
            x, y = r * math.cos(t), r * math.sin(t)
            if x0 <= x <= x1 and y0 <= y <= y1:
                hit = True
    if hit:
        feats.append("ring")
    c = MARKINGS["cross"]
    if (y0 == 0 and x1 > c["inner"] and x0 < c["outer"]) or (x0 == 0 and y1 > c["inner"] and y0 < c["outer"]):
        feats.append("cross")
    if a == 3 or b == 3:
        feats.append("edge")
    return feats


SLABS = {}     # (a, b) -> piece name
for a in range(4):
    for b in range(4):
        f = slab_features(a, b)
        SLABS[(a, b)] = ("SP_Pad_%d%d" % (a, b)) if f else ("SP_Pad_Plain_A" if (a + b) % 2 == 0 else "SP_Pad_Plain_B")

for si in range(PAD_SLABS):
    for sj in range(PAD_SLABS):
        # Slab middle from the pad's middle (m), then turn it back into the north-east quarter.
        px, py = 2 * si + 1 - PAD_SLABS, 2 * sj + 1 - PAD_SLABS
        turns = 0
        while not (px > 0 and py > 0):
            px, py = py, -px          # turn by -90 degrees
            turns += 1
        a, b = (px - 1) // 2, (py - 1) // 2
        put(SLABS[(a, b)], PAD_I0 + 2 * si + 1, PAD_J0 + 2 * sj + 1, 0, FACE_OF_TURNS[turns % 4], "pad")

# Kerb ring round the whole footprint (the slab's raised edge), outside faces out; corners have a light post.
put("SP_K_Corner", 0, 0, 0, "S", "kerb")
put("SP_K_Corner", W - 1, 0, 0, "E", "kerb")
put("SP_K_Corner", W - 1, D - 1, 0, "N", "kerb")
put("SP_K_Corner", 0, D - 1, 0, "W", "kerb")


def kerb(n):
    return "SP_K_Light" if n % 4 == 2 else ("SP_K_Drain" if n % 4 == 0 else "SP_K_Edge")


for i in range(1, W - 1):
    put(kerb(i), i, 0, 0, "S", "kerb")
    put(kerb(i + 1), i, D - 1, 0, "N", "kerb")
for j in range(1, D - 1):
    put(kerb(j + 1), 0, j, 0, "W", "kerb")
    put(kerb(j), W - 1, j, 0, "E", "kerb")

# Apron: the walkway between the pad and the building (i 17) and the forecourt in front of the building (j 1..4) are the
# game's Concrete floor (the blueprint lays it under the whole footprint); trench drains and the door mat are pieces.
BX0, BX1, BY0, BY1 = 18, 23, 5, 16           # the control building's wall cells
DOOR_I = 21
for j in (4, 8, 12):
    put("SP_A_Drain", 17, j, 0, "S", "apron")
put("SP_A_Drain", 19, 2, 0, "E", "apron")
put("SP_A_Drain", 22, 2, 0, "E", "apron")
put("SP_A_Mat", DOOR_I, BY0 - 1, 0, "S", "apron")

# The control building: 6 x 12 cells of 3 m walls; control room (north, glass to the pad) and fabrication shop (south,
# roller doors to the pad), a partition with a door between them.
PART_J = 10
put("SP_W_Corner", BX0, BY0, 0, "S")
put("SP_W_Corner", BX1, BY0, 0, "E")
put("SP_W_Corner", BX1, BY1, 0, "N")
put("SP_W_Corner", BX0, BY1, 0, "W")
for i, p in zip(range(BX0 + 1, BX1), ("SP_W_Louvre", "SP_W_Plain_A", "SP_D_Main", "SP_W_Pipes")):
    put(p, i, BY0, 0, "S", "door" if p.startswith("SP_D_") else "wall")
for i, p in zip(range(BX0 + 1, BX1), ("SP_W_Plain_B", "SP_W_Louvre", "SP_W_Plain_A", "SP_W_Plain_B")):
    put(p, i, BY1, 0, "N")
for j in range(BY0 + 1, BY1):
    if j in (7, 8):
        put("SP_D_Roller", BX0, j, 0, "W", "door")
    elif j in (6, 9):
        put("SP_W_Jamb", BX0, j, 0, "W")
    elif j == PART_J:
        put("SP_W_Tee", BX0, j, 0, "W")
    else:
        put("SP_W_Window", BX0, j, 0, "W")
for j in range(BY0 + 1, BY1):
    p = "SP_W_Tee" if j == PART_J else "SP_W_Louvre" if j == 8 else "SP_W_Pipes" if j == 13 else \
        ("SP_W_Plain_A" if j % 2 else "SP_W_Plain_B")
    put(p, BX1, j, 0, "E")
for i in range(BX0 + 1, BX1):
    if i == 20:
        put("SP_D_Inner", i, PART_J, 0, "S", "door")
    else:
        put("SP_W_Inner", i, PART_J, 0, "S")

# Inside: control room consoles look out over the pad (operators sit east of them, facing west); the fabrication bench
# (where flying machines are made and mended) along the shop's east wall, worked from the west.
put("SP_P_Console", 19, 12, 0, "E", "prop")      # 2 x 1, cells j 11-12
put("SP_P_Console", 19, 15, 0, "E", "prop")      # cells j 14-15
put("SP_P_Chair", 20, 12, 0, "W", "prop")
put("SP_P_Chair", 20, 14, 0, "W", "prop")
put("SP_P_ServerRack", 22, 14, 0, "W", "prop")
put("SP_P_ServerRack", 22, 15, 0, "W", "prop")
put("SP_P_FabBench", 22, 7, 0, "W", "prop")      # 3 x 1, cells j 6-8
put("SP_P_PartsRack", 22, 9, 0, "W", "prop")
put("SP_P_GasBottles", 19, 9, 0, "E", "prop")
# Outside, by the door and the pad's north-east corner (as in the picture).
put("SP_P_CrateLarge", 19, 4, 0, "S", "prop")
put("SP_P_CrateSmall", 20, 4, 0, "S", "prop")
put("SP_P_GasBottles", 22, 4, 0, "S", "prop")
put("SP_P_CrateLarge", 17, 16, 0, "S", "prop")
put("SP_P_CrateSmall", 17, 15, 0, "E", "prop")

# Roof (level 1) on top of the walls: edge tiles carry the parapet on their outside.
for i in range(BX0, BX1 + 1):
    for j in range(BY0, BY1 + 1):
        corner = {(BX0, BY0): "S", (BX1, BY0): "E", (BX1, BY1): "N", (BX0, BY1): "W"}.get((i, j))
        if corner:
            put("SP_F_RoofCorner", i, j, 1, corner, "floor")
        elif j == BY0:
            put("SP_F_RoofEdge", i, j, 1, "S", "floor")
        elif j == BY1:
            put("SP_F_RoofEdge", i, j, 1, "N", "floor")
        elif i == BX0:
            put("SP_F_RoofEdge", i, j, 1, "W", "floor")
        elif i == BX1:
            put("SP_F_RoofEdge", i, j, 1, "E", "floor")
        else:
            put("SP_F_Roof", i, j, 1, "S", "floor")
put("SP_P_Radar", 20, 14, 1, "W", "prop")        # 2 x 2, cells 19-20 x 13-14
put("SP_P_Dish", 22, 16, 1, "W", "prop")         # cells 21-22 x 15-16
put("SP_P_Antennas", 22, 12, 1, "S", "prop")
put("SP_P_ACUnit", 22, 8, 1, "W", "prop")        # cells 21-22 x 7-8
put("SP_P_Dome", 20, 11, 1, "S", "prop")
put("SP_P_Beacon", 18, 5, 1, "S", "prop")
put("SP_P_Beacon", 23, 16, 1, "S", "prop")

SIZES = {"SP_P_Console": [2, 1], "SP_P_FabBench": [3, 1], "SP_P_Radar": [2, 2], "SP_P_Dish": [2, 2],
         "SP_P_ACUnit": [2, 2]}
for name in set(SLABS.values()):
    SIZES[name] = [2, 2]

# The listed cell is the footprint's max-x / max-y corner cell for even sizes, its middle cell for odd ones.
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
    sx, sy = e["size"]
    if e["face"] in ("E", "W"):
        sx, sy = sy, sx
    i0 = e["i"] - (sx - 1 if sx % 2 == 0 else sx // 2)
    j0 = e["j"] - (sy - 1 if sy % 2 == 0 else sy // 2)
    for di in range(sx):
        for dj in range(sy):
            layer = "floor" if e["kind"] == "floor" else "thing"
            key = (i0 + di, j0 + dj, e["level"], layer)
            if key in seen:
                raise SystemExit("two pieces in one cell %s: %s and %s" % (key, seen[key]["piece"], e["piece"]))
            if not (0 <= key[0] < W and 0 <= key[1] < D):
                raise SystemExit("off the footprint: %s" % e)
            seen[key] = e

pieces = sorted({e["piece"] for e in out})
slab_info = {SLABS[k]: {"quarterSlab": list(k), "features": slab_features(*k),
                        "padXY": [2 * k[0] + 1, 2 * k[1] + 1]} for k in SLABS}
doc = {"comment": __doc__.strip().splitlines()[0],
       "frame": "cells i 0-24 (W->E), j 0-17 (front/south->rear/north); Blender x = i + 0.5 - 12.5, y = j + 0.5 - 9, "
                "z = 3 * level, front = -Y",
       "cellsX": W, "cellsY": D, "padMiddleBlender": [PAD_MID[0] - W / 2, PAD_MID[1] - D / 2], "markings": MARKINGS,
       "slabs": slab_info, "pieces": pieces, "count": len(out), "instances": out}
path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "layout.json")
with open(path, "w") as f:
    json.dump(doc, f, indent=0)
print(len(out), "instances,", len(pieces), "pieces:", " ".join(pieces))
