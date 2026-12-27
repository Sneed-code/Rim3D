#!/usr/bin/env python3
"""Astra briefs for the hospital (22) and the aircraft hangar (23), docs/design/preset-buildings.md, written from kit.py.

    python3 tools/presets/big_briefs.py OUT_DIR

The rules are new_briefs.py's; only what differs (own walls on the ground, no plinth, no slab storage rules) is said here.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from kit import KIT  # noqa: E402
from new_briefs import RULES  # noqa: E402

CLINIC, HALL = "06_clinic.jpg", "08_workshop.jpg"
JOBS = {   # job: (idea picture, new shared materials it may add, pieces); H1 and A1 first, the rest reuse what they made
    "H1_shell": (CLINIC, "FT_N_LimeRender (hand-floated off-white), FT_N_BoardCast (warm grey board-marked concrete, boards along X), FT_N_CreamPanel (washable panel, fine orange-peel), FT_N_Linen",
                 ["FT_H_Base_A", "FT_H_Base_B", "FT_H_Wall_A", "FT_H_Wall_B", "FT_H_Window", "FT_H_WindowFin", "FT_H_Corner", "FT_H_Tee"]),
    "A1_walls": (HALL, "FT_N_HallSteel (dull green paint on rolled sheet, chalky, touched up), FT_N_WiredGlass, FT_N_PaintedBlock",
                 ["FT_A_Wall_A", "FT_A_Wall_B", "FT_A_Top_A", "FT_A_Top_B", "FT_A_TopLight", "FT_A_Corner", "FT_A_Tee", "FT_A_Partition", "FT_A_PartitionGlass", "FT_A_Door"]),
    "H2_inside": (CLINIC, "FT_N_SpeckleRubber (floor), FT_N_CeilingTile, FT_N_FrostedGlass, FT_N_RoofPaver",
                  ["FT_H_Inner", "FT_H_InnerGlass", "FT_H_InnerTee", "FT_H_DoorGlass", "FT_H_DoorBay", "FT_H_DoorIn", "FT_H_Floor", "FT_H_FloorLamp", "FT_H_Roof",
                   "FT_H_RoofLamp", "FT_H_Stair"]),
    "A2_door_roof": (HALL, "FT_N_DoorCloth (coated canvas), FT_N_FoilWool (insulation behind wire), FT_N_MilkySheet, FT_N_Plywood",
                     ["FT_A_BigDoor", "FT_A_BigDoorHead", "FT_A_Roof", "FT_A_RoofEdge", "FT_A_RoofCorner", "FT_A_RoofTruss", "FT_A_RoofSky", "FT_A_RoofLamp", "FT_A_Floor",
                      "FT_A_FloorLamp"]),
    "H3_theatre": (CLINIC, "FT_N_ClinicEnamel (soft white, fine peel), FT_N_VinylPad",
                   ["FT_H_SurgeryTable", "FT_H_ImplantTable", "FT_H_Scanner", "FT_H_Anaesthesia", "FT_H_ScanDesk"]),
    "A3_pad": (HALL, "FT_N_PadConcrete (one 4096 set for an 4 x 4 m slab is fine), FT_N_RoadPaint",
               ["FT_A_PadIn", "FT_A_PadSide", "FT_A_PadSideB", "FT_A_PadCorner", "FT_A_Stand", "FT_A_Windsock", "FT_A_JibHoist"]),
    "H4_ward": (CLINIC, "none beyond the library unless a piece needs it",
                ["FT_H_LimbPrinter", "FT_H_LimbRack", "FT_H_MedStore", "FT_H_ScrubSink", "FT_H_InstrumentCart", "FT_H_NurseDesk", "FT_H_WaitSeats", "FT_H_Curtain", "FT_H_Gurney"]),
    "A4_gear": (HALL, "none beyond the library unless a piece needs it",
                ["FT_A_MendBench", "FT_A_ServiceStair", "FT_A_EngineStand", "FT_A_Tug", "FT_A_FuelCart", "FT_A_PartsRack"]),
    "H5_outside": (CLINIC, "none beyond the library unless a piece needs it", ["FT_H_Parapet", "FT_H_ParapetCorner", "FT_H_Canopy", "FT_H_Sign", "FT_H_RoofPlant"]),
    "FIX": (CLINIC, "none", ["FT_H_WindowBase", "FT_H_CornerBase", "FT_H_TeeBase", "FT_A_CornerTop", "FT_A_TeeTop"]),
}
# The last job also corrects finished pieces: open pieces/<Piece>.glb, change only what is said, export it again.
FIXES = """
## Finished pieces to correct
Open the finished `pieces/<Piece>.glb` (or your own source of it), change ONLY what is said here, keep name, size, parts and materials, export it again
and list it in this job's `pieces_FIX.json` too. No new textures.
- `FT_H_Wall_A`, `FT_H_Wall_B`: thirty stand side by side, and the vertical joint at every cell edge draws a grid. Take the vertical joints away: the render
  runs on unbroken from cell to cell. One joint stays, along X at the floor line.
- `FT_H_Corner`, `FT_H_Tee`: these stand upstairs. No moss or splash at the foot; it now belongs to the new Base ones.
- ALL glass (`FT_N_Glass` in every finished piece with a pane: windows, doors, partitions, TopLight, cabinets): from outside the panes read as vivid
  green. Plain clear glass: COLOR_0 on the faces 0.93 to 1.0 and neutral, green only within 1 cm of the pane's edges. A small script over all files.
- `FT_A_TopLight`: the glazing band reaches both cell edges, so ten in a row are one long window with a slim bar at each edge, half of it in each cell.
- `FT_A_BigDoor`, `FT_A_BigDoorHead`: fourteen stand side by side. Take the patch off the lower one, and leave the motor housing out of the upper one:
  only straps and pulleys repeat. Seen from 20 m every panel shows the same round light patch and a dark line at each cell edge, so the door reads as tiles:
  even out the shading (vertex colours equal at both cell edges, no patch in the middle), and no vertical weld at the edge. It must read as one long sheet.
- `FT_A_RoofSky`: the sheet is a 3 mm skin, not a slab: thin edge, light comes through (its own object `FT_A_RoofSky_Glass` in FT_N_Glass's settings with the milky
  texture), a third of the leaf litter, small and scattered.
- `FT_H_DoorIn`: the leaf looks like old barn wood. Smooth sealed light oak veneer, fine straight grain up and down, satin; use FT_N_Hardwood at half
  scale with the relief at a fifth, tinted light.
- `FT_A_Floor`, `FT_A_FloorLamp`, `FT_H_Canopy`: the plywood is too orange and coarse. Greyer, trodden (the canopy: weathered pale), grain at real size.
- `FT_A_Stand`: take the round rust blotches away, they have no cause. Rust only round the tie-down rings and along the drain, oil under the middle.
- `FT_A_Windsock`: no red and white. Undyed canvas in two worn tones, one darker green band at the mouth.
Any other finished piece whose weak spots are listed at the end of its job's critique_*.md: leave it.
"""
HEROES = {"FT_H_SurgeryTable", "FT_H_ImplantTable", "FT_H_Scanner", "FT_H_LimbPrinter", "FT_A_EngineStand", "FT_A_Tug"}
TRIS = {n: "4k" for n in ("FT_H_Floor", "FT_H_Roof", "FT_A_Floor")}          # a building holds hundreds of these
TRIS.update({n: "10k" for n in ("FT_H_FloorLamp", "FT_H_RoofLamp", "FT_A_Roof", "FT_A_RoofEdge", "FT_A_RoofSky", "FT_A_FloorLamp", "FT_H_Parapet")})
TRIS.update({n: "12k" for n in KIT if KIT[n]["kind"] == "wall" and n.startswith(("FT_H_", "FT_A_"))})
TRIS.update({"FT_H_WindowFin": "16k", "FT_A_BigDoor": "14k", "FT_A_BigDoorHead": "16k", "FT_A_RoofTruss": "18k", "FT_A_RoofLamp": "20k", "FT_A_RoofCorner": "16k",
             "FT_A_PadIn": "20k", "FT_A_PadSide": "20k", "FT_A_PadSideB": "20k", "FT_A_PadCorner": "24k", "FT_A_Corner": "24k", "FT_A_Tee": "20k",
             "FT_H_ImplantTable": "120k", "FT_H_SurgeryTable": "100k", "FT_H_Scanner": "110k", "FT_H_LimbPrinter": "130k", "FT_A_EngineStand": "150k", "FT_A_Tug": "120k"})

CUTS = (   # (text of new_briefs.RULES, what stands there for these two buildings)
    ("Everything is fictional set furniture; racks and cases are EMPTY, the game puts its own items in them.",
     "They are the parts of two buildings put together on a 1 m grid: a three-storey hospital and a hangar with two 14 x 6 m doors. Racks and cabinets are EMPTY, the game puts its own items in them."),
    ("`ref/{ref}` is the approved idea picture. Match its mood, materials and proportions for your pieces; the table\nwins on sizes. Ignore anything yellow, orange or striped in it, and everything standing in it that is not your piece: the\n"
     "owner wants the vats EMPTY (liquid only) and the racks EMPTY, in tight space-saving rows.",
     "`ref/{ref}` is an approved picture of a smaller building in the same colony: match its mood and materials, not its shapes; the table wins\non everything. `ref/plan_*.png` show where your pieces stand. Ignore anything yellow, orange, red-crossed or striped in the pictures."),
    ("goods rub, rust under fixings, drips under valves, splash at the foot, algae low in the shade.",
     "goods rub, rust under fixings, drips under valves, splash at the foot, algae low in the shade. Inside the hospital things are clean: rich in\n  detail and grain, no dirt. The hangar is used every day: oil, tyre rubber, scuffs, but looked after."),
    ("z -0.5 (foot band) to 3.0, outside towards -Y.", "z 0 to exactly 3.0 (no foot band, nothing below z 0), outside towards -Y. Walls stack: the top of one meets the foot of the next "
     "without a line you wouldn't build. Profiles and joints sit at the same height on every wall piece."),
    ("(walls, catwalk, slab, banks, conveyor, pipe wall)", "(walls, doors in a row, floors, roofs, parapets, pad slabs, canopy)"),
    ("Upper floors: walking surface at z 0, structure to z -0.25.", "Upper floors and roofs: walking surface at z 0, structure to z -0.25 unless the table says more; they repeat hundreds of times, so patterns must meet at every edge "
     "and no mark may stand out."),
    ("2048 px repeating at real size about 2 m across, {lib}", "2048 px repeating at real size about 2 m across. ALREADY MADE in `textures/`: reuse them unchanged (green steel, bare steel, galvanised, stainless, cast iron, brass, "
     "concrete, rain-washed concrete, hardwood, grey timber, rubber, canvas, leather, felt, glass, fluid). New ones you may add: {lib}."),
)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    rules = RULES
    for old, new in CUTS:
        if old not in rules:
            sys.exit("new_briefs.RULES changed, not found: " + old[:60])
        rules = rules.replace(old, new)
    for job, (ref, lib, pieces) in JOBS.items():
        rows = []
        for n in pieces:
            e = KIT[n]
            cells = e["size"][0] * e["size"][1]
            tris = TRIS.get(n) or ("30k" if cells <= 1 else "60k" if cells <= 3 else "90k")
            parts = ", ".join(f"`{n}_{p}`" for p in e.get("parts", [])) or "-"
            slots = (e.get("storage") or {}).get("slots", "-")
            desc = e["desc"] if "Hero piece" in e["desc"] or n not in HEROES else "Hero piece. " + e["desc"]
            rows.append(f"| `{n}` | {e['size'][0]} x {e['size'][1]} | {tris} | {parts} | {slots} | {desc} |")
        with open(os.path.join(out, f"BRIEF_{job}.md"), "w") as f:
            f.write(f"# Rim3D hospital and hangar, job {job}: {', '.join(pieces)}\n{rules.format(ref=ref, lib=lib, rows=chr(10).join(rows), job=job)}{FIXES if job == 'FIX' else ''}")
    made = [n for _, _, p in JOBS.values() for n in p]
    left = [n for n, e in KIT.items() if e["batch"] in ("FT_Hospital", "FT_Ward", "FT_Hangar", "FT_Flight") and made.count(n) != 1]
    print(f"{len(JOBS)} briefs, {len(made)} pieces")
    if left:
        sys.exit("no job, or more than one, makes: " + ", ".join(left))


if __name__ == "__main__":
    main()
