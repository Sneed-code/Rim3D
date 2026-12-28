# How roofs and ceilings are built (the shapes)

sneed, 2026-12-25: "roofs are simple incomplete have gaps dont auto have the sides on them". So roofs, ceilings and the plain
roofs of rooms are no longer drawn cell by cell in Unreal. Their shapes are made in the sim plugin, without Unreal, from
nothing but the cells of the building, by one set of rules that closes on any room shape.

Code: `ColonySim/RoofShell.h`, `Private/RoofShell.cpp` (shapes), `PitchedRoofs::shellOf` and `wallAt` (what goes in). Drawn by
`UPitchedRoofSubsystem` and `ULevelsSubsystem`, materials from `URoofLookSubsystem`. Tests: `Tests/RoofShellTests.cpp`.

## Decks (ceilings and room roofs)

`buildRoofDeck` covers its cells and the walls that carry them, out to 4 cm past the wall's outer face, never the empty half
of a wall's cell. It has thickness (ceilings 20 cm, room roofs 12 cm), boards or metal sheet on top, boards under it, a board
round every edge and beams every 2 m. Built 32 m at a time, with a cell of margin, so neighbouring pieces meet exactly.
A cell drawn by something else (a styled floor, a mountain) gets no edge towards it.

## Pitched roofs

- `RoofPlan` splits any shape into up to four rectangles, each a gable of its own; where two meet, the higher slope wins, so
  valleys come by themselves. A more irregular shape (a round house) gets a hipped roof. The game's rules (shells bursting
  on the roof, the slope shown to the sim) read the same plan, so what is drawn is what is hit.
- `buildPitchedRoof` lays shingles or tiles in overlapping rows, ridge caps, valley strips, eaves with fascia, gutter,
  brackets, rafter ends and downpipes, barge boards on the ends, a vent in each gable, rafters and boards under it.
- **The sides close by themselves**: at the wall's outer face, up to the underside of the roof, in the surface of the wall
  below. A missing tile is a hole with cut edges; its neighbours stay closed.
- `body` is always drawn; `trim` (gutters, caps, rafter ends, vents, beams) only within 90 m and without a shadow.

## No gaps, tested

The tests shoot rays from inside eight shapes and 40 random buildings: none may leave except through a hole that was made.
600 random buildings with 1,500 rays each were run once in the cloud (2026-12-25), none leaked.

## Materials

`assets/stuff_textures.json`: `roof_shingles` (a sheet of single shingles cut from three wood scans by
`tools/roofs/shingle_sheet.py`, kept in `assets/textures/roofs`), `roof_tiles`, `roof_timber`, `roof_sheet`, `roof_metal`, and
`wood` for boards; the art steps `stuff-textures` and `surface-materials` make them. They look new; weather comes from
base wear. Without them a plain colour is drawn and the log says which is missing.

## Cost

Only what changed is built again: each roof and each 32 m piece has a signature of what it was made from. A wall built or
broken anywhere is looked at four times a second at most.
