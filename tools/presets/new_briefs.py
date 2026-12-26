#!/usr/bin/env python3
"""Astra briefs for the pieces of buildings 19 to 21 (docs/design/preset-buildings.md), written from kit.py.

    python3 tools/presets/new_briefs.py OUT_DIR

One BRIEF_<job>.md per job. They follow the newest art rules (2026-12-26): no safety colours, no pre-fractured chunks,
cheap previews, two passes. The concept pictures go beside them as ref/19..21.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from kit import KIT  # noqa: E402

JOBS = {   # job: (reference picture, pieces); the first job makes the shared library and runs alone
    "A1_racks": ("21_armoury.jpg", ["FT_P_LongRack", "FT_P_RowRack", "FT_P_HeavyRack", "FT_P_MeleeWall", "FT_P_GunCase", "FT_P_ShellRack",
                                    "FT_P_GunBench", "FT_P_RollerTable"]),
    "G1_vats": ("19_mech_growing_hall.jpg", ["FT_G_Vat", "FT_G_RepairBay", "FT_G_BodyHoist", "FT_G_CoreEncoder"]),
    "A2_bunker": ("21_armoury.jpg", ["FT_W_Bunker", "FT_W_BunkerPier", "FT_W_Blast", "FT_D_Blast", "FT_D_Vault", "FT_U_Slab", "FT_U_Slab_B", "FT_U_Slab_C",
                                     "FT_K_Wing", "FT_K_WingR"]),
    "B1_boats": ("20_boathouse.jpg", ["FT_B_Cradle", "FT_B_NetRack", "FT_B_BoatBench", "FT_B_Outboard", "FT_B_RopeWall"]),
    "G2_plant": ("19_mech_growing_hall.jpg", ["FT_G_NutrientTanks", "FT_G_PipeWall", "FT_G_CoreRack", "FT_G_ChargeDock", "FT_G_Gestator",
                                              "FT_U_Catwalk", "FT_U_CatwalkEnd"]),
    "B2_fish": ("20_boathouse.jpg", ["FT_B_GutTable", "FT_B_IceMachine", "FT_B_FishBins", "FT_B_Smoker", "FT_B_DryingRack"]),
    "A3_ground": ("21_armoury.jpg and 20_boathouse.jpg", ["FT_K_Berm", "FT_K_Berm_B", "FT_K_BermCorner", "FT_P_VentStack", "FT_P_LightningMast",
                                                         "FT_K_SlipApron", "FT_B_CrabPots", "FT_B_MooringPost"]),
}
TRIS = {"FT_G_Vat": "180k", "FT_G_RepairBay": "120k", "FT_P_RowRack": "70k", "FT_B_Cradle": "150k", "FT_G_Gestator": "120k", "FT_B_NetRack": "80k", "FT_U_Slab": "15k",
        "FT_K_Berm": "50k", "FT_K_BermCorner": "70k", "FT_U_Catwalk": "20k", "FT_U_CatwalkEnd": "22k"}

RULES = """
(work alone, nobody answers questions; finish in one run; medium effort, two passes)

These are game models for Rim3D, a private single-player colony game (Unreal Engine 5.8, photoreal, hot wet tropical
frontier world). Everything is fictional set furniture; racks and cases are EMPTY, the game puts its own items in them.
`ref/{ref}` is the approved idea picture. Match its mood, materials and proportions for your pieces; the table
wins on sizes. Ignore anything yellow, orange or striped in it, and everything standing in it that is not your piece: the
owner wants the vats EMPTY (liquid only) and the racks EMPTY, in tight space-saving rows.

## Look (the owner's rules, newest first)
- Colony style: rough frontier industry. Dull green painted steel, board-marked concrete, oiled hardwood, galvanised metal; patched,
  repaired, a little scorched, with the machinery showing.
- Realistic, detailed, used-looking, right the first time. Three sizes of detail on every piece: outline, parts, surface.
- No flat colours, no large empty surfaces, no bare simple shapes: a plain plate, clamp or tube gets layers, folds, tapers,
  recesses, fasteners. Hard edges are bevelled; nothing ends in a clean cut.
- Every part down to bolts has real material: grain, small bumps, slight tone differences. Nothing is plain grey.
- It must look good with all wear switched off. Wear is a light layer on top and each mark has a cause: bright metal where hands and
  goods rub, rust under fixings, drips under valves, splash at the foot, algae low in the shade.
- NO safety colours: no yellow, no orange, no hazard stripes, no warning triangles. No words or logos; small stencilled numbers are fine.
- No toy-clean plastic. Glass is real: thickness, tiny unevenness, dust, edge tint. Lamps and screens look real switched OFF
  (housing, reflector, diffuser, bulb or LED dots); never a flat glowing sheet or disc.
- Cloth, nets and rope hang and sag from how they are held. Neighbours and repeats inside a piece are not identical copies.

## Technical
- Metres, Blender +Z up, glTF from Blender's exporter at default settings. Origin at the middle of the footprint on the floor
  (z 0), the front (where a person works or opens it) towards -Y. Cells are 1 x 1 m; stay inside the footprint less 5 cm all round, except
  pieces that must join their neighbours (walls, catwalk, slab, banks, conveyor, pipe wall), which reach the cell edge exactly.
- Walls and doors: 1.0 m along X, 0.25 m thick about y 0 unless the table says more, z -0.5 (foot band) to 3.0, outside towards -Y. A door's
  frame is the piece and its moving leaf a separate object with its origin on the pivot. Wall-mounted pieces: flat back at +Y, real
  height above z 0. Upper floors: walking surface at z 0, structure to z -0.25.
- Build from the REAL separate parts, each its own closed mesh (posts, plates, hinges, trays), touching where they are fixed. The game breaks a
  model along those parts, so no welded blob and NO pre-fractured chunks. Watertight, normals out, no n-gons, scale 1, clean UVs.
- Separate objects named in the table, origin on their pivot or axis. Glass is always its own object in material FT_N_Glass, liquid in FT_N_Fluid.
- Storage slots: one empty per slot, `<Piece>_Slot01`..., at the middle of the slot's FLOOR, with custom property `size` = [x, y, z] metres.
  The slots must be free of any mesh. Rows run left to right seen from the front, lower tiers first.
- One more object per piece, `<Piece>__Frame`: what it looks like half built (bare posts, chassis, formwork), inside the finished
  surface, 10 to 30 % of the triangles.
- Materials: ONE shared library for all these jobs, names `FT_N_*`, files `textures/T_FT_N_<Name>_BaseColor/_Normal/_ORM.png` (OpenGL normals; R AO,
  G roughness, B metal), 2048 px repeating at real size about 2 m across, {lib}
  Start from CC0 photo scans (Poly Haven, ambientCG, several per material blended; look in /home/user/astra/texlib and
  /mnt/project-files/ro6qp7/furniture/texlib and textures first). About 1,000 px per metre on anything a player walks up to. Unique 4096 paint only where the
  table says hero.
- Export `pieces/<Piece>.glb` with textures embedded and material names kept (export_materials="EXPORT"). `pieces.json`: list with `name`, `size`, `bounds`, `tris`,
  `materials`, `parts` (name, pivot, axis), `sockets` (name `Slot01`..., `at` [x, y, z], `size`), `frame`.

## Pieces
| Piece | Cells x,y | Triangles up to | Separate parts | Slots | What it is |
|---|---|---|---|---|---|
{rows}

## Checks before you finish
Every piece, part, slot and frame exists; bounds as above; front at -Y; watertight; names kept after re-import; joining pieces put side by side show no gap or step; `python3
tools/check_surfaces.py pieces/` (copy beside this brief) passes with no plain part; no yellow or orange anywhere.

## Pictures: cheap ones only
No scenery, no room, no scene. One reused setup: plain mid-grey ground, soft sky plus sun, a 1.8 m figure for size. Check renders 640 px, 32
samples. Final `contact_sheet_{job}.jpg` (at most 2400 px wide) from the exported GLBs read into a fresh scene: each piece whole at eye level, and one view of each
from about 1 m. Joining pieces: three in a row in one view.

## Passes
A: shape and parts, side by side with the reference. B: surface. Then look at the sheet from far, from about 10 m and from about 2 m, list the emptiest or fakest spots and fix
them in one go. A third pass only for a fault still plainly visible. Re-render only what changed. Short `critique_{job}.md`; `REPORT_{job}.md` at most 20
lines, with what is still weak said honestly. At most 2 Blender processes at once.
"""


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for k, (job, (ref, pieces)) in enumerate(JOBS.items()):
        rows = []
        for n in pieces:
            e = KIT[n]
            cells = e["size"][0] * e["size"][1]
            tris = TRIS.get(n) or ("30k" if cells <= 1 else "60k" if cells <= 3 else "90k")
            parts = ", ".join(f"`{n}_{p}`" for p in e.get("parts", [])) or "-"
            slots = (e.get("storage") or {}).get("slots", "-")
            hero = " Hero piece." if n in ("FT_G_Vat", "FT_B_Cradle", "FT_D_Vault") else ""
            rows.append(f"| `{n}` | {e['size'][0]} x {e['size'][1]} | {tris} | {parts} | {slots} | {e['desc']}{hero} |")
        lib = ("which YOU make in this job (about 12: green steel, bare steel, galvanised, dark cast iron, concrete, oiled hardwood, grey "
               "timber, rubber, canvas and leather, felt, glass, stainless); later jobs reuse it." if k == 0 else
               "ALREADY MADE by job A1_racks in `textures/` here: reuse it unchanged and add at most 4 new materials of your own.")
        text = RULES.format(ref=ref, lib=lib, rows="\n".join(rows), job=job)
        with open(os.path.join(out, f"BRIEF_{job}.md"), "w") as f:
            f.write(f"# Rim3D buildings 19 to 21, job {job}: {', '.join(pieces)}\n{text}")
    print(f"{len(JOBS)} briefs, {sum(len(p) for _, p in JOBS.values())} pieces")
    left = [n for n, e in KIT.items() if e["batch"] in ("FT_Armoury", "FT_Grow", "FT_Boats") and not any(n in p for _, p in JOBS.values())]
    if left:
        sys.exit("no job makes: " + ", ".join(left))


if __name__ == "__main__":
    main()
