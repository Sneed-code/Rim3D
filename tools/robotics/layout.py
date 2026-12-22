#!/usr/bin/env python3
"""Robotics facility (sneed 2026-12-22): the cell-by-cell layout of the pre-made structure (docs/design/robotics-facility.md).

    python3 tools/robotics/layout.py        writes tools/robotics/layout.json and checks it

Frame as the star port's: cell (i, j), i = 0..22 west to east, j = 0..17 front (south) to rear. Level 0 is the ground,
level 1 the roof on its 3 m walls. Blender: x = i + 0.5 - 11.5, y = j + 0.5 - 9, z = 3 * level, front = -Y. "face" is where
the piece's own front (local -Y) points.
"""
import json
import os

W, D = 23, 18
ROT = {"S": 0, "E": 90, "N": 180, "W": -90}
J0, J1 = 6, 17                      # the building's front and rear wall rows
FRAMES = (0, 5, 10, 17, 22)         # portal frames
DOORS = range(11, 17)               # the 6 m opening
MON = range(6, 17)                  # the ridge monitor
SIZES = {"RoboticsFacility": (5, 3), "RF_P_TestStand": (3, 3), "RF_P_DroneRack": (3, 1), "RF_P_Mill": (3, 2), "RF_P_Workbench": (3, 2), "RF_P_Printer": (2, 1),
         "RF_P_PartsRack_A": (2, 1), "RF_P_PartsRack_B": (2, 1), "RF_P_ElecBench": (3, 1), "RF_P_Console": (3, 1), "RF_P_ToolWall": (2, 1),
         "RF_P_RobotBay": (2, 2), "RF_P_Pallet": (2, 1), "RF_P_Board": (2, 1), "RF_P_RainTank": (2, 2), "RF_P_Solar": (2, 3),
         "RF_P_Crane": (1, 8)}
out = []


def put(piece, x, y, level=0, face="S", kind="prop"):
    """x, y: the footprint's lowest cell corner (after turning)."""
    sx, sy = SIZES.get(piece, (2, 2) if piece.startswith("RF_K_") else (1, 1))
    tx, ty = (sy, sx) if face in "EW" else (sx, sy)
    out.append({"piece": piece, "i": x, "j": y, "level": level, "face": face, "kind": kind, "size": [sx, sy], "cells": [tx, ty],
                "blender": {"x": x + tx / 2 - W / 2, "y": y + ty / 2 - D / 2, "z": 3.0 * level, "rotZ": ROT[face]}})


def block(n):
    return "RF_W_Block_" + "ABCD"[n % 4]


def louvre(n):
    return "RF_W_Louvre_" + "AB"[n % 2]


def main():
    wall = lambda p, x, y, f="S": put(p, x, y, 0, f, "door" if p.startswith("RF_D_") else "wall")
    for x, y, f in ((0, J0, "S"), (W - 1, J0, "E"), (W - 1, J1, "N"), (0, J1, "W")):
        wall("RF_W_Corner", x, y, f)
    front = {1: louvre(0), 2: "RF_W_Window", 3: "RF_D_Main", 4: "RF_W_Block_D", 5: "RF_W_Post", 6: "RF_W_Window", 7: "RF_W_Window", 8: "RF_W_Block_A",
             9: "RF_W_Sign", 10: "RF_W_Jamb", 17: "RF_W_Jamb", 18: "RF_W_Block_C", 19: louvre(0), 20: louvre(1), 21: "RF_W_Block_B"}
    front.update({i: "RF_D_Bay" for i in DOORS})
    for i, p in front.items():
        wall(p, i, J0)
    for i in range(1, W - 1):
        p = "RF_W_Post" if i in FRAMES else louvre(i) if i in (2, 3, 7, 8, 12, 13, 14, 19, 20) else block(i)
        wall(p, i, J1, "N")
    for j in range(J0 + 1, J1):
        wall(louvre(j) if j in (9, 10, 13, 14) else "RF_W_Block_D" if j == 8 else block(j), 0, j, "W")
        wall(louvre(j) if j in (8, 9, 13, 14) else "RF_D_Main" if j == 11 else block(j), W - 1, j, "E")
        wall("RF_D_Inner" if j == 13 else "RF_W_Glass", 5, j, "W")

    # Hall.
    put("RoboticsFacility", 11, 11)
    put("RF_P_DroneRack", 11, 16)
    put("RF_P_DroneRack", 14, 16)
    put("RF_P_Mill", 6, 15)
    put("RF_P_Printer", 9, 16)
    put("RF_P_ToolWall", 6, 10, 0, "E")
    put("RF_P_PartsRack_B", 6, 12, 0, "E")
    put("RF_P_ToolCart", 9, 12, 0, "W")
    put("RF_P_Pallet", 8, 7)
    put("RF_P_Crates", 6, 7, 0, "E")
    put("RF_P_PartsRack_A", 6, 8, 0, "E")
    put("RF_P_Workbench", 8, 9)
    put("RF_P_Pallet", 17, 7)
    put("RF_P_Crates", 7, 7, 0, "S")
    put("RF_P_TestStand", 19, 7, 0, "W")
    put("RF_P_RobotBay", 20, 12, 0, "W")
    put("RF_P_PartsRack_A", 17, 16)
    put("RF_P_PartsRack_B", 19, 16)
    put("RF_P_ToolCart", 18, 12, 0, "E")
    # Control and electronics room.
    put("RF_P_Console", 4, 8, 0, "W")
    put("RF_P_Chair", 3, 9, 0, "E")
    put("RF_P_ElecBench", 1, 9, 0, "E")
    put("RF_P_Chair", 2, 10, 0, "W")
    put("RF_P_Board", 1, 13, 0, "E")
    put("RF_P_Server", 1, 16)
    put("RF_P_Server", 2, 16)
    put("RF_P_BatteryCab", 3, 16)
    put("RF_P_BatteryCab", 4, 16)
    # Outside: rain tanks, air unit, the launch deck in front of the doors.
    put("RF_P_RainTank", 6, 4)
    put("RF_P_RainTank", 20, 4)
    put("RF_P_AirUnit", 1, 5)
    put("RF_P_Crates", 18, 5)
    for a in range(4):
        for b in range(3):
            put(f"RF_K_Deck_{a}{b}", 10 + 2 * a, 2 * b, 0, "S", "pad")

    # Roof: front slope faces S, rear slope the same pieces turned round.
    for i in range(W):
        for j in range(J0, J1 + 1):
            south = j < J0 + 6
            r = j - J0 if south else J1 - j
            end = "EndL" if (i == 0) == south else "EndR"
            mon = r >= 4 and i in MON
            if mon:
                var = ("EndL" if (i == MON[0]) == south else "EndR") if i in (MON[0], MON[-1]) else "Frame" if i in FRAMES else "Mid"
            else:
                var = end if i in (0, W - 1) else "Frame" if i in FRAMES else "Mid"
            name = f"RF_R_{'M' if mon else 'S'}{r}_{var}"
            if r == 2 and var == "Mid" and i in (2, 3, 7, 8, 12, 13, 14, 15, 19, 20):
                name = "RF_R_S2_Lamp"
            put(name, i, j, 1, "S" if south else "N", "floor")
    put("RF_P_Solar", 18, 7, 1, "S", "roofprop")
    put("RF_P_Solar", 20, 7, 1, "S", "roofprop")
    put("RF_P_Mast", 3, 8, 1, "S", "roofprop")
    put("RF_P_Turbine", 1, 8, 1, "S", "roofprop")
    put("RF_P_Turbine", 19, 15, 1, "N", "roofprop")
    for i, j in ((8, 9), (15, 9), (8, 14), (15, 14)):
        put("RF_P_Fan", i, j, 1, "S" if j < 12 else "N", "roofprop")
    put("RF_P_Crane", 11, 8, 1, "S", "roofprop")

    seen = {}
    for e in out:
        for dx in range(e["cells"][0]):
            for dy in range(e["cells"][1]):
                k = (e["i"] + dx, e["j"] + dy, e["level"], "floor" if e["kind"] == "floor" else "thing")
                if k in seen:
                    raise SystemExit(f"two pieces in one cell {k}: {seen[k]} and {e['piece']}")
                if not (0 <= k[0] < W and 0 <= k[1] < D):
                    raise SystemExit(f"off the footprint: {e}")
                seen[k] = e["piece"]
    # Everything a colonist walks to is reachable: flood the free cells from the front door.
    free = {(i, j) for i in range(W) for j in range(D) if (i, j, 0, "thing") not in seen or seen[(i, j, 0, "thing")].startswith(("RF_D_", "RF_K_", "RF_P_Chair"))}
    todo, got = [(3, 5)], {(3, 5)}
    while todo:
        x, y = todo.pop()
        for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if q in free and q not in got:
                got.add(q)
                todo.append(q)
    lost = sorted(q for q in free - got if J0 < q[1] < J1)
    for e in out:
        if e["kind"] == "prop" and e["level"] == 0:
            fx, fy = {"S": (0, -1), "N": (0, 1), "E": (1, 0), "W": (-1, 0)}[e["face"]]
            cx = e["i"] + (e["cells"][0] if fx > 0 else -1 if fx < 0 else e["cells"][0] // 2)
            cy = e["j"] + (e["cells"][1] if fy > 0 else -1 if fy < 0 else e["cells"][1] // 2)
            if (cx, cy) not in got and not e["piece"].startswith(("RF_P_RainTank", "RF_P_AirUnit", "RF_P_Chair", "RF_P_Crates", "RF_P_Board", "RF_P_Pallet")):
                raise SystemExit(f"no way to the front of {e['piece']} at {e['i']},{e['j']} (cell {cx},{cy})")
    doc = {"comment": __doc__.splitlines()[0], "cellsX": W, "cellsY": D, "pieces": sorted({e["piece"] for e in out}), "count": len(out),
           "unreached": lost, "instances": out}
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "layout.json"), "w") as f:
        f.write(json.dumps(doc).replace('{"piece"', '\n{"piece"') + "\n")
    print(len(out), "instances,", len(doc["pieces"]), "pieces; cut-off cells:", lost)


if __name__ == "__main__":
    main()
