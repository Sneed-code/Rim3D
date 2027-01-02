"""Draws the tower of the Count's mission (docs/design/story.md "The Count's mission"): a real building of four storeys with the hospital
kit's walls, whose stairs lie at opposite ends, so that every floor has to be crossed. Its front is the south side. The tower's mass over it
is scenery (CityVenuePreset.cpp, the venue's `over`).

    python3 tools/story/tower.py            writes data/blueprints/story/FT_RegencyTower.json
    python3 tools/story/tower.py --rows     and prints the floors
"""
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "../..")
sys.path.insert(0, os.path.join(ROOT, "tools/presets"))
import layout  # noqa: E402
import make_preset  # noqa: E402
from plans import PLANS  # noqa: E402

W, D = 30, 24
STAIR_W, STAIR_E = (1, 17), (28, 3)     # the foot cell's north neighbour: three cells climbing north


def storey(level, doors, holes):
    """One floor as rows from north to south: outer walls with windows, two walls across, and the rooms' side walls."""
    ground = level == 0
    floor = "T" if ground else "u"
    g = {(i, j): floor for i in range(W) for j in range(D)}
    for i in range(W):
        for j in (0, D - 1):
            g[(i, j)] = "#" if i % 4 in (0, 1) or ground and j else "g"
    for j in range(D):
        for i in (0, W - 1):
            g[(i, j)] = "g" if j in (3, 4, 6, 7, 11, 12, 16, 17, 20, 21) and not (ground and j > 12) else "#"
    for i in range(1, W - 1):
        g[(i, 9)] = "j" if i % 5 in (2, 3) and level != 2 else "i"
        g[(i, 14)] = "i"
    for j in range(15, D - 1):
        for i in (5, 14, 22):
            g[(i, j)] = "i"
    for j in range(1, 9):
        g[(24, j)] = "j" if j in (3, 5, 6) else "i"
    for i, j in ((5, 14), (14, 14), (22, 14), (24, 9)) + tuple((i, D - 1) for i in (5, 14, 22)) + ((24, 0), (0, 9), (0, 14), (W - 1, 9), (W - 1, 14)):
        g[(i, j)] = "#" if i in (0, W - 1) or j in (0, D - 1) else "i"
    for i, j, c in doors:
        g[(i, j)] = c
    for c in holes:
        g[c] = " "
    return ["".join(g[(i, j)] for i in range(W)) for j in range(D - 1, -1, -1)]


def well(at):
    return [(at[0], at[1] + k) for k in range(3)]


ACROSS = [(3, 14, "d"), (9, 14, "d"), (18, 14, "d"), (25, 14, "d")]      # from the back rooms into the passage
LEVELS = {
    0: storey(0, ACROSS + [(14, 0, "D"), (15, 0, "D"), (10, 23, "D"), (6, 9, "d"), (20, 9, "d"), (24, 4, "d")], []),
    1: storey(1, ACROSS + [(16, 9, "d"), (24, 7, "d")], well(STAIR_W)),
    2: storey(2, ACROSS + [(8, 9, "d"), (24, 7, "d")], well(STAIR_E)),
    3: storey(3, ACROSS + [(14, 9, "d"), (15, 9, "d"), (24, 2, "d")], well(STAIR_W)),
}


def furniture():
    """What stands about: cover to fight from, and a house somebody lives and works in."""
    out = [("FT_H_Stair", *STAIR_W, "N", 0), ("FT_H_Stair", *STAIR_E, "N", 1), ("FT_H_Stair", *STAIR_W, "N", 2)]
    # The hall: who comes in stands before the desk.
    out += [("FT_P_ReceptionDesk", 13, 6, "S", 0), ("FT_P_OfficeChair", 14, 7, "S", 0), ("FT_P_Sofa", 3, 2, "N", 0), ("FT_P_CoffeeTable", 3, 3, "N", 0),
            ("FT_P_Sofa", 3, 4, "S", 0), ("FT_P_Sofa", 20, 2, "N", 0), ("FT_P_CoffeeTable", 20, 3, "N", 0), ("FT_P_Sofa", 20, 4, "S", 0), ("PlantPot", 8, 2, "S", 0), ("PlantPot", 11, 7, "S", 0),
            ("PlantPot", 18, 7, "S", 0), ("PlantPot", 22, 7, "S", 0), ("PlantPot", 1, 7, "S", 0), ("FT_P_Flagpole", 10, 8, "S", 0), ("FT_P_Flagpole", 18, 8, "S", 0),
            # its guard room, the post room, the store
            ("FT_P_ControlDesk", 26, 7, "S", 0), ("FT_P_GunRack", 26, 1, "N", 0), ("FT_P_Locker", 28, 1, "N", 0), ("FT_P_Shelf", 7, 22, "S", 0), ("FT_P_Shelf", 12, 22, "S", 0),
            ("FT_P_Desk", 7, 16, "N", 0), ("FT_P_FileCabinet", 13, 16, "W", 0), ("FT_P_PalletStack", 12, 19, "S", 0), ("FT_P_PalletStack", 16, 21, "S", 0), ("FT_P_PalletStack", 17, 21, "S", 0),
            ("FT_P_PalletStack", 20, 17, "S", 0), ("FT_P_BatteryBank", 24, 21, "S", 0), ("FT_P_BatteryBank", 26, 21, "S", 0), ("FT_P_ServerRack", 28, 18, "W", 0),
            ("FT_P_ServerRack", 28, 19, "W", 0), ("PlantPot", 12, 10, "S", 0), ("PlantPot", 23, 13, "S", 0)]
    for level, seed in ((1, 0), (2, 1)):
        for k, i in enumerate((3, 8, 13, 18)):                            # the big office before you, desks across it
            for j in (3, 6):
                if (level, i, j) not in ((2, 8, 6), (1, 18, 6)):
                    out += [("FT_P_Desk", i, j, "SN"[(k + seed) % 2], level), ("FT_P_OfficeChair", i, j + (-1 if (k + seed) % 2 == 0 else 1), "NS"[(k + seed) % 2], level)]
        out += [("FT_P_FileCabinet", 1, 1, "N", level), ("FT_P_FileCabinet", 2, 1, "N", level), ("PlantPot", 23, 1, "S", level), ("FT_P_Bookcase", 11, 8, "S", level),
                ("PlantPot", 6, 13, "S", level), ("FT_P_Sofa", 12, 10, "N", level), ("PlantPot", 28, 13, "S", level)]
    # First floor: meeting room, kitchen, where the guards sleep. Second: machines that listen, arms, a room for questions.
    out += [("FT_P_MapTable", 8, 18, "S", 1), ("FT_P_Whiteboard", 7, 22, "S", 1), ("FT_P_Chair", 8, 20, "S", 1), ("FT_P_Chair", 10, 20, "S", 1), ("FT_P_Chair", 8, 17, "N", 1),
            ("FT_P_KitchenBench", 16, 22, "S", 1), ("FT_P_Fridge", 20, 22, "S", 1), ("FT_P_TableSquare", 18, 18, "S", 1), ("FT_P_Chair", 17, 18, "E", 1), ("FT_P_Chair", 20, 19, "W", 1),
            ("FT_P_Bunk", 24, 21, "S", 1), ("FT_P_Bunk", 26, 21, "S", 1), ("FT_P_Bunk", 28, 21, "S", 1), ("FT_P_Locker", 23, 17, "E", 1), ("FT_P_Locker", 23, 18, "E", 1),
            ("FT_P_ServerRack", 7, 21, "S", 2), ("FT_P_ServerRack", 8, 21, "S", 2), ("FT_P_ServerRack", 9, 21, "S", 2), ("FT_P_ServerRack", 7, 18, "S", 2), ("FT_P_ServerRack", 8, 18, "S", 2),
            ("FT_P_ServerRack", 9, 18, "S", 2), ("FT_P_ControlDesk", 11, 16, "N", 2), ("FT_P_GunRack", 16, 22, "S", 2), ("FT_P_GunRack", 18, 22, "S", 2), ("FT_P_AmmoCrate", 21, 21, "S", 2),
            ("FT_P_AmmoCrate", 21, 20, "S", 2), ("FT_P_AmmoCrate", 15, 17, "S", 2), ("FT_P_ArmourStand", 20, 22, "S", 2), ("FT_P_Desk", 25, 18, "S", 2), ("FT_P_Chair", 25, 19, "S", 2),
            ("FT_P_Chair", 26, 16, "N", 2)]
    # The top: a living room with the city at its feet, and her bedroom beside it.
    out += [("FT_P_Bar", 2, 8, "S", 3), ("FT_P_BarStool", 2, 6, "N", 3), ("FT_P_BarStool", 4, 6, "N", 3), ("FT_P_Sofa", 10, 2, "N", 3), ("FT_P_CoffeeTable", 10, 3, "N", 3), ("FT_P_Sofa", 10, 5, "S", 3),
            ("FT_P_Armchair", 8, 3, "E", 3), ("FT_P_TV", 18, 8, "S", 3), ("FT_P_Sofa", 18, 5, "N", 3), ("FT_P_Piano", 21, 2, "S", 3), ("PlantPot", 1, 1, "S", 3), ("PlantPot", 23, 8, "S", 3),
            ("PlantPot", 6, 1, "S", 3), ("FT_P_DoubleBed", 27, 7, "S", 3), ("FT_P_EndTable", 26, 8, "S", 3), ("FT_P_Wardrobe", 27, 1, "N", 3), ("FT_P_Bookcase", 8, 22, "S", 3),
            ("FT_P_GrandDesk", 9, 19, "S", 3), ("FT_P_OfficeChair", 10, 20, "S", 3), ("FT_P_PokerTable", 17, 18, "S", 3), ("FT_P_Chair", 16, 18, "E", 3), ("FT_P_Chair", 19, 19, "W", 3),
            ("FT_P_Shower", 28, 22, "S", 3), ("FT_P_Basin", 26, 22, "S", 3), ("FT_P_Toilet", 24, 22, "S", 3), ("FT_P_Sofa", 10, 13, "S", 3), ("PlantPot", 20, 10, "S", 3)]
    return out


hospital = next(p for p in (PLANS.values() if isinstance(PLANS, dict) else PLANS) if p["id"] == "22_hospital")
# A strip of paving before the front door and one behind the back one: everything else lies three metres further in.
FRONT = 3
for lv in LEVELS:
    LEVELS[lv] = [" " * W] + LEVELS[lv] + [("    ________  ______  ________" if lv == 0 else " " * W)] * FRONT


def further(at):
    return tuple([at[0], at[1] + FRONT, *at[2:]])


PLAN = {"id": "22_regency", "name": "Regency House", "sizeText": "30 x 24 m, four storeys", "why": "The Count's mission.",
        "own": dict(hospital["own"], second=lambda i, j, along: (i + j) % 2 * 2, floors={"T": "SterileTile", "o": "WoodFloor", "_": "Concrete"},
                    upper=lambda i, j, lv, lamp: "FT_H_FloorLamp" if lamp else "FT_H_Floor"),
        "levels": LEVELS, "props": [(p[0], *further(p[1:])) for p in furniture()],
        "rooms": {k: further(v) for k, v in {"Hall": (10, 4, 0), "Passage": (15, 12, 0), "West stairs": (3, 16, 0), "Guard room": (26, 4, 0), "Office": (10, 1, 1), "East stairs": (26, 4, 1), "Bunks": (25, 17, 1),
                  "Listening room": (6, 16, 2), "Arms": (17, 18, 2), "Questions": (24, 16, 2), "Living room": (14, 5, 3), "Her room": (25, 5, 3), "Study": (8, 17, 3)}.items()}}


def main():
    made = layout.build(PLAN)
    if "--rows" in sys.argv:
        for lv, rows in LEVELS.items():
            print(lv, *rows, sep="\n")
    things, terrain = ({d["defName"]: d for path in sorted(glob.glob(os.path.join(ROOT, "data/defs", kind, "*.json"))) for d in json.load(open(path, encoding="utf-8"))}
                       for kind in ("Things", "Terrain"))
    bp = make_preset.blueprint_of(made, things, terrain, {})
    missing = sorted({p["def"] for p in bp["parts"]} - set(things) - set(terrain))
    if missing:
        sys.exit("no defs for " + ", ".join(missing))
    with open(os.path.join(ROOT, "data/blueprints/story/FT_RegencyTower.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(bp, separators=(", ", ": ")).replace("}, {", "},\n {") + "\n")
    print(len(bp["parts"]), "parts,", bp["sizeX"], "x", bp["sizeY"])


if __name__ == "__main__":
    main()
