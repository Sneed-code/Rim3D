#!/usr/bin/env python3
"""Writes the Astra briefs for the Frontier Tropical kit (docs/design/preset-buildings.md) from kit.py and sounds.py.

    python3 tools/presets/make_briefs.py

Out: tools/codex_assets/astra/presets/_ft_shared.md (rules every model batch follows), FT_<Batch>.md for the six model
batches, FT_Sounds.md and FT_Assembly.md. run_ft.ps1 puts the batch brief (with _ft_shared.md appended) in the job
folder as BRIEF.md. Rerun after editing kit.py so the briefs and the game agree.
"""
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from kit import KIT  # noqa: E402
import sounds  # noqa: E402

OUT = os.path.join(ROOT, "tools", "codex_assets", "astra", "presets")
BATCHES = ["FT_Shell", "FT_Base", "FT_Props_Living", "FT_Props_Care", "FT_Props_Work", "FT_Props_Social"]
INTRO = {
    "FT_Shell": "the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared "
                "material library** (`textures/`) every later batch reuses, so get the materials right here.",
    "FT_Base": "the ground and structure: floor materials, the plinth skirt, steps, ramp, stair, ladder, upper floors, "
               "gallery, ceilings, the corrugated roof kit and the roof fittings.",
    "FT_Props_Living": "living furniture and fittings: beds, lockers, wardrobes, desks, chairs, kitchens, bathrooms, "
                       "sofas, tables, shelves, lights, fans, plants.",
    "FT_Props_Care": "food, medicine and chemistry: mess tables, kitchen, cold racks, hospital, refinery, brewery, drug lab.",
    "FT_Props_Work": "work and power: racking, forklift, workshop machines, research benches, generator, batteries, "
                     "solar, wind, tanks, hydroponics.",
    "FT_Props_Social": "prison, defence, trade, recreation, barn and HQ props.",
}
BUDGET = {"wall": "30k", "fence": "12k", "door": "35k (leaf included)", "terrain": "material only",
          "trim": "10k", "access": "25k (stair 40k)", "upper": "8k", "roof": "6k", "roofFitting": "30k"}


def used_in():
    out = {}
    for f in sorted(glob.glob(os.path.join(HERE, "layouts", "[0-9]*.json"))):
        with open(f) as fh:
            L = json.load(fh)
        for p in set(L["pieces"]) | {x["piece"] for x in L["fittings"]}:
            out.setdefault(p, []).append(L["id"][:2])
    return out


def prop_budget(e):
    cells = e["size"][0] * e["size"][1]
    return "15k" if cells <= 1 else "40k" if cells <= 3 else "80k" if cells <= 8 else "120k"


def table(batch, users, only=None):
    rows = ["| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |",
            "|---|---|---|---|---|---|---|---|"]
    for n, e in KIT.items():
        if e["batch"] != batch or (only is not None and n not in only):
            continue
        parts = ", ".join(f"`{n}_{p}`" for p in e.get("parts", [])) or "-"
        st = e.get("storage") or {}
        slots = (f"{st['slots']} ({', '.join(st.get('stores', []))})" if st.get("slots") else
                 "tank gauge" if st.get("tank") else f"{st['plants']} plant spots" if st.get("plants") else "-")
        tris = BUDGET.get(e["kind"]) or prop_budget(e)
        extra = []
        if e.get("ceiling"):
            extra.append("hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling")
        if e.get("wall"):
            extra.append("wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face")
        if e.get("auto"):
            extra.append("placed by the game automatically")
        if e.get("motion"):
            extra.append(f"leaf motion {e['motion']}" + (f", {e['distance']} m" if e.get("distance") else ""))
        if e.get("sleepingSlots"):
            extra.append(f"{e['sleepingSlots']} sleeping places")
        desc = e["desc"].replace("|", "/") + ("" if not extra else " *(" + "; ".join(extra) + ")*")
        rows.append(f"| `{n}` | {e['size'][0]} x {e['size'][1]} | {e['mat']} | {parts} | {slots} | {tris} | "
                    f"{', '.join(users.get(n, ['-']))} | {desc} |")
    return "\n".join(rows)


SHARED = r"""# Frontier Tropical kit: rules for every model batch  [Codex Astra 6.3, medium]

You work alone and nobody will answer questions: make every decision yourself. Each job makes only a few pieces (its
part of a batch) so there is time to make every one of them to final quality: the "FINAL QUALITY" rules appended to
this brief win over everything else. Keep your final report terse.

## What this is
Rim3D is a 3D colony game (RimWorld-like) on a hot, wet tropical frontier world. sneed approved 18 concept pictures of
colony buildings in one style, **"Frontier Tropical Industrial"**, and the game builds them from ONE shared modular kit:
1 m wall pieces, doors, floors, roof parts and furniture props. The player places a building from the game's
"Pre-made" blueprints and colonists build it **piece by piece**; every piece is its own thing with its own hit points,
so it can be shot, blown apart and repaired on its own. Each piece must therefore look finished from every side that
shows once its neighbours are gone, ships **pre-fractured chunks** for when it breaks and a **construction frame** for
while it is being built.

Inputs in this folder: `concepts/NN_name.jpg` (with `concepts/buildings.json`: what each building is for and holds) (the 18 approved pictures: THE look to hit; the batch brief says which
matter most), `layouts/NN_name.json` (each building's game layout: every piece instance with its cell, level, facing,
`size` and Blender transform; the authority on sizes and positions), `plans/NN_name.png` (floor plans, 1 square =
1 m, front at the bottom), and for every batch after FT_Shell `shared_textures/` (the material library FT_Shell made).

## The look (most important; sneed judges it against the concepts)
Photoreal, AAA current-gen (Unreal 5 Nanite), NOT stylised, NOT low-poly:
- raised **concrete plinth** 0.5 m on piers; **sage-green steel portal frames** and posts (RHS, bolted base plates);
  **rendered off-white block** walls with a concrete plinth band at the foot; **weathered off-white corrugated iron
  roofs** with deep eaves, sage rafter tails, quad gutters and **rain tanks**; **teak louvres** and **insect-mesh
  verandas**; ribbed **roller doors**; solar panels; **safety-orange** stencils and trims, yellow bollards and nosings.
- Tropical wear everywhere: rain streaks under every sill and ledge, black mould and green algae low down and in shade,
  **red-dust splash** on the lowest 0.3 m, rust blooms at fixings and laps, sun-faded paint chipped on edges, leaf
  litter in gutters and corners. Furniture is sturdy colony-issue: steel, teak and canvas, a bit worn, practical.
- No text or logos except small generic stencils and numbers. Original design: do not copy any game.
Realism checklist: real bevels on every edge (no razor edges); bolts, rivets, hinges, latches, mesh wires and grates as
geometry where seen within 3 m (normal map beyond); real thickness on sheet metal, glass and fabric; no floating parts;
no flat untextured areas; nothing plastic-looking unless it is plastic; roughness variation (wet glossy, dusty matte);
no baked lighting/AO in base colour; **no visible tiling at 3 m or 30 m**; neighbouring copies of a piece look a little
different (UV offset per piece, A/B variants where the kit has them).

## Textures (high resolution, no pixelation)
- ONE **shared material library** for the whole kit, `textures/`: each material a **4096 x 4096** PNG set
  `T_<Material>_BaseColor.png` (sRGB), `_Normal.png` (OpenGL +Y), `_ORM.png` (R AO, G roughness, B metallic, **A paint
  mask**: white where the player may later repaint, such as trims, door leaves, frames), `_Emissive.png` only for
  glowing materials. Material names start with `FT_`.
- FT_Shell makes the library (about 16 materials, e.g. `FT_Render`, `FT_BlockPaint`, `FT_Concrete`, `FT_SteelSage`,
  `FT_SteelGalv`, `FT_SteelOrange`, `FT_Corrugated`, `FT_Teak`, `FT_Mesh`, `FT_Glass`, `FT_TileWhite`, `FT_Panel`,
  `FT_Rubber`, `FT_Lights`, `FT_Stencils`, `FT_Inside`). Later batches **reuse it** (from `shared_textures/`, by
  material name) and may add **at most 8 new materials** of their own (fabric, mattress, ceramic, screens, wood finish,
  props metal...), named `FT_<Batch>_<Name>`, in their own `textures/`.
- Tileable with world-scale UVs (UVs may run outside 0..1) and/or trim sheets; **texel density at least 1024 px per
  metre** on everything seen from 1-3 m; macro variation baked in. Make every texture yourself (Blender nodes baked to
  images, numpy/Pillow). No downloaded textures.
- `FT_Inside` is what broken pieces show on fracture faces: block cores and mortar, concrete aggregate with bent rebar,
  torn steel edges, splintered timber end grain, foam core for panels.
- Pieces reference materials **by name**; embed the images in the GLBs too (Blender default). The game imports the
  library once by material name.

## Game rules every piece must follow (or it will not fit)
- Units metres, Blender +Z up, glTF via Blender's exporter at default settings (Y-up in the file).
- One cell = 1 x 1 m, one storey = 3 m. **Each piece is modelled in its own local frame, origin at the centre of its
  footprint at floor level (z 0), its front/outside facing -Y.** `size` [x, y] is the footprint in cells along its own
  X and Y. layouts/*.json `blender` (x, y, z, rotZ degrees about +Z) places each instance; z 0 of a ground piece is the
  **plinth top** (0.5 m above the natural ground) except fences, gates, security walls, yards and the beacon pad, which
  stand on the natural ground (their z 0).
- **Walls** (1 x 1 cell): exactly 1.0 m along X (x -0.5..0.5), **0.25 m thick centred (y -0.125..0.125)**, floor to
  3.0 m (z 0..3). Exterior walls continue **down to z -0.5** as the concrete plinth band, flush with the outside face,
  with a drip groove at z 0. Outside details (sills, frames, downpipes, lights, the cooler box) may stand proud up to
  0.30 m outside (-Y), inside details up to 0.15 m. Ends at x = +-0.5 clean so neighbours meet with no gaps or doubled
  faces; the plinth band, girt line (z 2.4) and stains continue across neighbours. **Piers** fill the whole cell
  (0.5 x 0.5 m block pier with the sage RHS post) and finish all four sides, so any corner/tee/cross/end looks right.
- **Doors** (1 x 1 cell, wall rules): the frame is the piece; the leaf is a separate object `<Piece>_Leaf` with its
  origin on its pivot: hinge doors pivot on the left edge seen from outside and swing inward (+Y); slide gates slide
  along +X; roller doors lift (+Z) into the hood. pieces.json `parts` gives the pivot, axis and motion.
- **Upper floors and ceilings**: top surface at z 0, structure down to z -0.25. **Roof kit**: modelled flat in its own
  frame, the game tilts and lays it along each slope.
- **Props**: origin at footprint centre, bottom at z 0, front (where a colonist works, sits or opens it) facing -Y.
  Free 0.05 m all round inside the footprint (no part outside it except overhanging tops of at most 0.1 m).
  Wall props: flat back on the +Y side (the wall), modelled at their real height above the floor; ceiling props: top
  is the fixing plate (the game hangs them under the ceiling, whose underside is 2.75 m above the floor).
- **Separate parts** named in the batch table (`<Piece>_Leaf`, `_Glass`, `_Blades`, `_Fan`, `_Door`, `_Lid`, `_Net`,
  `_Rotor`, `_Head`, ...) are their own objects with their origin on their pivot/axis; glass is 6-20 mm thick, own
  object, material `FT_Glass`.
- **Storage props are EMPTY** (sneed: the game shows the items really stored in them, never baked-in contents): model
  the bare racks, shelves, bins and hooks, and add one empty per slot named `<Piece>_Slot01`, `_Slot02`, ... at the
  middle of the place a stack sits (bottom of the stack), with custom property `size` = [x, y, z] metres of room. The
  batch table gives the slot count. Fridges/lockers/wardrobes/safes have their door or lid as a separate part.
- Every piece **watertight**, consistent outward normals, no n-gons, applied transforms (scale 1), clean UVs.
- **Pre-fractured chunks** for every piece: objects `<Piece>__C01`, `__C02`, ... (double underscore), each closed,
  watertight, non-overlapping, origin at its own centre of mass; together they rebuild the intact piece exactly (same
  outside surface and materials). Break like the real material: block walls crack along mortar into blocks and render
  slabs, concrete into chunky lumps with bent rebar, steel sheet tears and bends along seams, frames snap into lengths,
  timber splits along the grain, glass into a few big shards, fabric parts tear loose with their frame. 6-12 chunks per
  wall/door, 4-6 per floor/roof piece, 4-12 per prop by size. Movable parts (door leaves, lids) get their own chunks
  `<Piece>_Leaf__C01...`. Chunks may total up to 1.6 x the intact triangles.
- **Construction frame** for every piece: `<Piece>__Frame`, what it looks like half built, in the same frame and
  footprint and INSIDE the finished surface (the game hides it once done): walls = the sage steel post + the bottom
  four block courses + mortar tubs; doors = the bare steel frame; floors/steps/ramps = formwork + rebar; roof parts =
  purlins only; props = the bare chassis (bed frame, rack uprights, bench legs and top frame). 10-30 % of the tris.
- **Triangle budgets** (intact piece; Nanite, so spend them on real detail) are in the batch table.

## Blender and rendering
Blender **5.3.1**: `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe -b --factory-startup -P <script>.py`
(check `--version` first; only if a script hits a 5.3 bug use 5.2 for that script and say so in the README). Keep all
build scripts in `scripts/` so the batch can be remade. Build from **shared procedural generators** (one wall generator
with options, one rack generator, one bed generator...) instead of one script per piece. Unreal stays 5.8.3 (you do not
use it). Render previews with Cycles, **GPU (OptiX/CUDA) if available, else CPU**, 64-128 samples, denoise,
1600 x 1200 unless said otherwise; render several previews per Blender session (do not start Blender once per image).

## Deliverables (in this folder)
1. `pieces/<Piece>.glb` for EVERY piece in the batch table: the intact object `<Piece>`, its separate parts, slot
   empties, `__Frame` and all `__Cnn` chunks (chunks and frame may be hidden; they must be in the file).
2. `textures/` (FT_Shell: the library; later batches: only their new materials).
3. `pieces.json`: a list, one entry per piece: `name`, `size`, `bounds` (min/max xyz), `tris`, `materials`, `parts`
   (name, pivot [x, y, z], axis, and for doors/lids a `motion` {`leaf`, `move` hinge_z | slide_x | slide_z, `angle` or
   `distance`}), `sockets` (name `Slot01`..., `at` [x, y, z], `size`), `frame` (name, tris), `chunks` (name,
   `centreOfMass`, `volume_m3`, `mass_kg` by material: block 1900, concrete 2400, steel 7850 by real sheet/tube
   thickness, timber 650, glass 2500, ceramic 2300, fabric/foam 80 kg/m3).
4. Previews from the GLBs re-imported into a fresh scene: per piece `previews/<Piece>.png` (three-quarter, front),
   `<Piece>_broken.png` (chunks pulled slightly apart), `<Piece>_frame.png`; plus the batch's own set previews (batch
   brief). Then `contact_sheet.jpg` LAST (all pieces + set previews, quality 85, at most 2400 px wide).
5. `README.md`: what was made, materials, tris per piece, anything not finished or changed (with the reason).
6. Final message: at most 10 lines (pieces done x/y, failed checks, anything sneed must know).

## Acceptance checks (run them yourself before the final report; list failures in README)
- every piece in the batch table exists in `pieces/` and `pieces.json`, with `__Frame` and at least the minimum chunks;
  every named separate part and every `SlotNN` empty exists;
- bounds inside the footprint rules above (walls exactly 1.0 x 0.25 x 3.0 plus allowed proud details and the plinth
  band); origin at footprint centre, floor at z 0; front faces -Y;
- watertight, no n-gons, scale 1, normals out; chunks rebuild the piece (volume within 3 %);
- no material outside the library + this batch's new ones; every texture 4096 and present;
- previews show no gaps at wall joins, no stretched UVs, no tiling, no floating parts.

## Quality loop (repeat until final; see FINAL QUALITY)
After the first build, put your previews next to the concepts and look as a picky AAA art director: does it read as
the same style and the same buildings, and as a real photographed object? Fix what reads fake or low-res (flat
areas, stretched UVs, tiling, plastic metal, missing bevels, gaps at joins, angular or pinched cushions, repetitive
grain, chunks or frames not matching their piece), write the defects and fixes into `critique.md`, render again, and
repeat while you can still name a visible improvement (2-5 passes for most pieces). Chunks and frames get the same
care as the intact piece where they show.

## A rejected draft exists (if `v1/` is in this folder)
A first, medium-effort version of this batch was rejected by sneed as a rushed draft (angular cushions, unnatural
pinching, repetitive wood grain, too little fabric and surface detail). It is in `v1/` for reference only: you may read
its scripts and reuse its measurements, sockets and pivots, but rebuild every piece of your part to final quality and
never copy its look.
"""

SETS = {
    "FT_Shell": "- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, "
                "glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and "
                "end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and "
                "rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.\n"
                "- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.\n"
                "- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.",
    "FT_Base": "- Floor materials (`FT_F_*`) are texture sets only (no piece mesh): put each in `textures/` as "
               "`T_FT_F_<Name>_*` and also a 2 x 2 m sample tile GLB `pieces/<Piece>.glb` (the game lays the material, the "
               "tile is for checking). `FT_K_Skirt` holds two objects (FT_K_Skirt and FT_K_SkirtDock).\n"
               "- Set previews: `set_plinth.png` (a 6 x 4 m plinth corner with skirt, steps, ramp, floor materials side by "
               "side), `set_roof.png` (a 6 x 5 m gable roof laid from sheet, ridge, eave, barge and gable louvre on a few "
               "walls, with a solar panel, tanks and turbine vent; the game tilts the sheets: tilt them 18 degrees for the "
               "preview), `set_upper.png` (stair up to a gallery and upper floor), `set_floors.png` (all floor materials).\n"
               "- Look hardest at concepts 02 apartments, 12 rec hall, 05 cold store, 17 HQ.",
}
PROPS_SET = ("- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) "
             "furnished with this batch's props as the plans use them; storage props shown EMPTY and once more "
             "`set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.\n"
             "- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).")


PART_SIZE = 5  # pieces per Astra job: small enough that nothing is rushed (sneed 2026-12-15)


def parts(batch):
    """The batch's pieces in kit order, cut into jobs of PART_SIZE (similar pieces sit together in kit.py)."""
    names = [n for n, e in KIT.items() if e["batch"] == batch]
    return [names[i:i + PART_SIZE] for i in range(0, len(names), PART_SIZE)]


def part_note(b, k, chunks):
    last = k == len(chunks)
    lib = ("This first part also makes the shared material library (`textures/`) every later job reuses: get every "
           "material to final quality here, with the material sheet preview.\n" if b == "FT_Shell" and k == 1 else "")
    return (f"## This job: part {k} of {len(chunks)} of {b}\n"
            f"Make ONLY the {len(chunks[k - 1])} pieces in the table below. The other parts of {b} are separate jobs that "
            f"run one after another in this same folder: never delete or change their files; in `pieces.json` add or "
            f"replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your "
            f"contact sheet is `contact_sheet_P{k}.jpg`; your notes go in `README.md` under a heading `Part {k}`.\n{lib}"
            + ("This is the batch's LAST part: after your pieces, also make the batch's set previews (below) from all "
               "parts' pieces and then the batch's `contact_sheet.jpg`.\n" if last else
               "The set previews are made by the batch's last part; you only preview your own pieces.\n"))


def main():
    os.makedirs(OUT, exist_ok=True)
    users = used_in()
    with open(os.path.join(OUT, "_ft_shared.md"), "w") as f:
        f.write(SHARED)
    for b in BATCHES:
        n = sum(1 for e in KIT.values() if e["batch"] == b)
        txt = (f"# {b} (whole batch; the queue runs it as the _P1.. parts below): Frontier Tropical kit, {n} pieces  [Codex Astra 6.3 HIGH, final quality]\n\n"
               f"This batch makes {INTRO[b]}\n\nThe rules every batch follows are in the second half of this file "
               f"(\"Frontier Tropical kit: rules for every model batch\"): read them first. Where this part says more, it wins.\n\n"
               f"## Pieces\n'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.\n\n"
               f"{table(b, users)}\n\n## Set previews and focus\n{SETS.get(b, PROPS_SET)}\n")
        with open(os.path.join(OUT, f"{b}.md"), "w") as f:
            f.write(txt)
        chunks = parts(b)
        for k, only in enumerate(chunks, 1):
            ptxt = (f"# {b} part {k}/{len(chunks)}: Frontier Tropical kit, {len(only)} pieces  [Codex Astra 6.3 HIGH, "
                    f"final quality]\n\nThis batch makes {INTRO[b]}\n\nThe rules every batch follows are in the second "
                    f"half of this file (\"Frontier Tropical kit: rules for every model batch\", then \"FINAL QUALITY\"): "
                    f"read them first. Where this part says more, it wins.\n\n{part_note(b, k, chunks)}\n"
                    f"## Pieces\n'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece."
                    f"\n\n{table(b, users, set(only))}\n\n## Set previews and focus\n{SETS.get(b, PROPS_SET)}\n")
            with open(os.path.join(OUT, f"{b}_P{k}.md"), "w") as f:
                f.write(ptxt)

    cues = sounds.cues()
    rows = ["| Cue | Sounds like | Loop | Variants | Length s |", "|---|---|---|---|---|"]
    for c, d in sorted(cues.items()):
        rows.append(f"| `{c}` | {d['label']} | {'yes' if d['loop'] else 'no'} | {d['variants']} | {d['tone']['seconds']} |")
    with open(os.path.join(OUT, "FT_Sounds.md"), "w") as f:
        f.write(f"""# FT_Sounds: Frontier Tropical building sounds, {len(cues)} cues  [Codex Astra 6.3 HIGH, final quality]

You work alone and nobody will answer questions. Make every cue to final quality (real, weighty, physical; listen-\ncheck each by analysis: spectrum, attack, tail, loudness, variations really different) and iterate until none sounds\nsynthetic or thin; final message at most 10 lines.

Rim3D is a 3D colony game on a hot, wet tropical frontier world. Its preset buildings (rendered block, sage-green
steel frames, corrugated iron roofs, teak louvres, insect screens, roller doors; see concepts/) need sounds for being
built, hit, broken and settling as debris, per material; doors and storage; machine hums; footsteps; work at benches;
rain on the tin roofs. The game picks one variant at random each time and places it in 3D.

## Make
- `cues/<Cue>/astra_1.wav` ... `astra_<Variants>.wav` for every cue below: **48 kHz, 16-bit, mono WAV**, peak -1 dBFS,
  no silence at the start (under 10 ms), short natural tail, no music, no voices.
- **Loops** (Loop yes): one file, exactly the given length, seamless (crossfade the loop point; check by playing it
  twice end to start), steady level.
- Variants differ for real (different impacts, pitch +-8 %, different debris patterns), not copies with gain changes.
- Realistic and physical: layer impacts, resonances, debris, room tone; break cues have a big hit, the structure
  giving way, and pieces falling (2-4 s); debris cues are the settling tail only.
- Make them yourself: synthesis and physical modelling with numpy/scipy (and free-licence recordings ONLY if you can
  name the CC0 source in README; prefer synthesis).

## Cues
{chr(10).join(rows)}

## Deliverables
`cues/` as above, `scripts/` (remakes everything), `README.md` (method per cue family, sources if any),
`contact.txt` (every file with length, peak dBFS, loop yes/no).

## Acceptance (check yourself, list failures in README)
Every cue folder exists with its variant count; all files 48 kHz/16-bit/mono; no clipping; loops click-free at the
seam; break cues 2-4 s, hit cues under 0.8 s, steps under 0.4 s; levels sensible relative to each other (a wall breaking
far louder than a fridge hum).
""")

    with open(os.path.join(OUT, "FT_Assembly.md"), "w") as f:
        f.write("""# FT_Assembly: build all 18 preset buildings from the kit and compare to the concepts  [Codex Astra 6.3 HIGH, final quality]

You work alone; final message at most 12 lines; iterate the renders and fixes until every building reads as its concept. Read the shared kit rules (`_ft_shared.md`)
first: the frames, origins and materials are as there.

## Inputs
`layouts/NN_*.json` (every instance: `piece`, `i`, `j`, `level`, `face`, `size`, `blender` {x, y, z, rotZ}; `plinth`
cells with `lift`; `terrain` floors; `roof` rectangles [i0, j0, i1, j1, level]; `fittings`), `concepts/`, `plans/`, and
the six delivered batch folders beside your own: `FT_Shell`, `FT_Base`, `FT_Props_Living`, `FT_Props_Care`,
`FT_Props_Work`, `FT_Props_Social` (each with `pieces/`, `pieces.json`, `textures/`; the library is FT_Shell's).

## Do
1. For each of the 18 layouts, assemble the building in Blender: natural ground plane (grass and red earth) at z -0.5
   relative to the layouts' z 0; the plinth as a 0.5 m raised slab on the `plinth` cells (0.75 for lift 0.75) with
   `FT_K_Skirt` along exposed edges; floor materials on the `terrain` cells; every instance at its `blender` transform
   (z + 0.5 for pieces on the plinth, natural-ground pieces at z 0 = ground, as in the shared rules); ceilings; the
   roof over each `roof` rectangle as a gable along the longer side, 18 degrees, laid from FT_R_Sheet/Ridge/Eave/
   Barge/GableVent with 0.6 m eaves; the `fittings` on the slope. Save `assembly/NN_name.blend`.
2. Render per building (Cycles GPU if available, 128 samples, 2000 x 1500): `renders/NN_concept.png` (isometric
   half-cutaway like the concept: front-left 3/4 from above, roof and front walls of the nearest rooms cut away),
   `renders/NN_outside.png` (eye height, warm late-afternoon sun, light haze), `renders/NN_inside.png` (the main room),
   and for 01, 06, 13: `renders/NN_broken.png` (two walls and a roof corner as chunks fallen apart, a door leaf off)
   and `renders/NN_building.png` (a third as `__Frame`, a third finished, a third missing).
3. **Fit check** per building, written to `fit/NN_name.json` and summarised in README: pieces that clip each other
   (intersection volume > 1 cm3, ignoring wall-to-pier joins), gaps between wall neighbours > 5 mm, doors whose leaf
   swing hits furniture, props outside their footprint, stair/ladder landings not meeting the floor (> 2 cm), roof
   eaves not reaching past the walls.
4. **Small fixes**: where a misfit is a piece's own fault and the fix is small (a bound, a pivot, an origin, a socket
   position, a UV seam), fix that piece in its batch folder (GLB + pieces.json entry; keep a note in that batch's
   README under "Fixed in assembly") and re-render. Do not remodel pieces; list bigger problems instead.
5. `contact_sheet.jpg` LAST: for each building its concept beside its concept-angle render (2 columns, 18 rows,
   at most 2400 px wide, quality 85).

## Acceptance
All 18 `.blend` files and renders exist; every instance in every layout placed (count matches `count`); fit report
lists zero clipping and zero landing errors, or the README says exactly which piece and why; side by side with its
concept each building reads as the same building in the same style.
""")
    print(f"briefs written to {OUT}")


if __name__ == "__main__":
    main()
