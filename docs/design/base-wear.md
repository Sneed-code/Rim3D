# Base wear: bases age by rules (branch bff9x8, 2026-12-22)

sneed: "that really awesome realistic feel even with custom base building". What players build looks new when it is built
and ages with the weather, feet, hands and fire. Looks only: nothing in the game reads it (RimWorld's buildings never age).

## What the sim keeps (`colony::BaseWear`)

Numbers are in `data/defs/Rules/BaseWearRules.json`. Marks go from 0 (new) to 1. Everything is per cell, saved (section
`baseWear`) and the same for the same game.

| Mark | Where | Grows with | Goes with |
|---|---|---|---|
| Stain (streaks, dust, mud splashes, rust on metal) | building cells beside open air | days, much faster in rain, faster when damaged, by stuff | repairs, rebuilding |
| Moss (algae, then cushions) | the same | dampness (shade x how often it rained lately) up to a cap, and warmth (none under 5 C): the wet tropics grow most, deserts none | slowly when it dries, repairs |
| Touch (scuffs, grease, scratches) | doors, what stands beside doors and walked cells, benches worked at | each passing, each minute of work | cleaning the floor beside it, repairs |
| Soot | what stands beside a lit torch, campfire, stove, smithy; anything beside a wild fire | hours lit, up to a cap per def (`soot`) | rain outdoors, cleaning, repairs |
| Worn floor | laid and upper floors | each step, work at a bench | a new floor |
| Path | bare soil, sand, mud, marsh | each step (3%) | grows back over 6 days |
| Roof age | thin roofs under the sky | as stain | a new roof |

- **Shade**: open air is 0.3, more with something close to the south (the sun side), beside walls, under trees and near
  water, a little random. So the back of a house goes green before its front.
- **When**: feet every game second, work and flames every minute, weather and growth every hour.
- A **replaced** building starts at 0 (marks belong to the thing, not the cell). **Repairs** take marks off by the share
  mended and the last hit point most of the rest. **Ruins** (`Unowned`) start old.
- A season (15 days) in the wet tropics is about 40% stained, a year about 85%.

This replaces the mud tracks the ground kept for itself ([ground-surface.md](ground-surface.md)): one path system, now
saved. Filth, blood and dirty clothes ([grime.md](grime.md)) are separate: they are things to clean.

## What it looks like new

sneed 2026-12-22: "more detail like thats great, but ideally from the get-go (and just changes with weathering)". So the
same node first gives every marked piece the detail it has on the day it is built, and the wear above goes on top:

- Grain, tool marks and small dents from 12 scans, three each for wood, stone, metal and the rest, as colour, dullness and
  real bumps (normals). Slow noise blends between them; wood's grain follows the boards, level on walls, along y on floors.
- Tone and warmth drift over a wall; each metal sheet and wooden board differs a little.
- On plain surfaces (`M_Surface`; modelled kits have their own): grooves and screws round metal sheets, nails in boards.
- A faint change of shine at hand height. No dirt, no rust: those are the weather's. The steel texture had rust from the
  start, so steel now uses a clean scan (`assets/stuff_textures.json`).
- What a cell is made of comes from the sim (`BaseWear::writeKinds`), packed with the ground's height in `T_WearHeight`
  (kind + 64 x height in 1/128 m; the kinds of all four storeys).
- It fades out between 12 and 32 m, the seams and screws between 6 and 15 m.
- Furniture and machines in `M_PropPBR` (branch 80c2db) have their own detail and take only the wear (`WetLookOwnDetail`).

## How it is drawn

Nothing per piece, so [big-bases.md](big-bases.md) keeps its gains: no redraws, no extra pieces, no draw calls.

- `UBaseWearSubsystem` copies the marks into two 1024 x 1024 textures (`T_WearPieces`, `T_WearGround`, one texel a cell,
  the four storeys in the four corners; ground level only on maps over 512 m) and the ground's height into `T_WearHeight`:
  once a game hour or when something is built, one storey a frame, only rows that changed.
- `-run=WetLook` puts a node (`WetLookWear`, code in `game/Source/Rim3DEditor/BaseWearShader.hlsl`) in every building
  material, over the damage cracks and under the wet: first the detail, then the wear. It finds its cell by world position, blends along a wall but never
  through it, and paints from 40 scans (ambientCG, CC0; `assets/wear_textures.json`): streaks from the top edge, mud from
  the ground up, rust patches where the material is metal, four mosses (not where hands and boots keep rubbing), grease at hand height, boot marks, soot. Moss and rust have bumps of their own scans.
- Slow noise picks among four scans of each kind, so no two stretches of wall match.
- Materials are shared with guns and animals, so only marked meshes wear: custom primitive data 35
  (`WetnessShared::MarkBasePiece`). **A new kind of building mesh must be marked** where its component is made.
- Options: `Gfx.SurfaceDetail` and `Gfx.BaseWear`, each Off, Low, High. Console: `Wear.Dump`, `Wear.Strength`.
- Art steps: `wear-textures` (download), then `wet-look` (runs again when the shader file changes).

## Checked

- Cloud: `BaseWearTests.cpp`; the shader file itself was run over a house aged by the sim's rules (WebGL, then rendered).
- **Not compiled in Unreal, no frame rates measured.** The `bigbase` smoke now ends with the base plain (all off), new,
  after a season and after a year: compare those four phases' frame rates and pictures.
- Known limits: glass houses and what stands on bridges over water are not
  marked.
