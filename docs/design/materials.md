# One set of materials for both games

sneed (2026-12-30): grain and detail on every material ever, true to its kind, right the first time, and the same rule for
this game and the later fantasy city game so nothing is done twice.

## What lays the detail on a new piece, from general to exact

| Layer | What it does | Where |
|---|---|---|
| 1 Everything | grain at real size from three sides, worn edges, dirty corners, rain streaks, its own shade for every part and every placed copy | city: `tools/materials/surface.py`; this game: `MicroSurfaceShader.hlsl` |
| 2 Family | metal shines where rubbed and is dull where left alone; wood grain follows the board and ends show rings; stone runs on from block to block | table `CL` in `surface.py`; the shader's metal branch |
| 3 Exact material | its own photo scan, real size, colour, gloss: oak is not recoloured pine | `assets/materials.json`, 119 rows, written by `tools/materials/catalogue.py` |
| 4 Kind of thing | a door has hinges, a lock, a handle; a wall has courses | the city's `gate.py` (table `NEED`); this game: art guide |
| 5 Place | how well kept: mostly clean, a few used, worn ones rare; wear is its own amount, near zero (`condition.md`) | `assets/condition.json`, `tools/materials/condition.py`; this game also `micro_surfaces.json` `age` |

A new piece only picks names from layer 3. Nobody paints grain by hand.

## Adding a material

1. A row in `catalogue.py`: a scan of that exact stuff (CC0, ambientCG or Poly Haven), how many metres the scan covers, colour, gloss.
2. `OUT=<folder with textures/> python3 tools/materials/forge.py NAME` makes colour, bumps and gloss (2048 pixels); its family's function adds
   what the scan lacks, and `enrich.py` lifts marks that are too weak, from the material's own scan.
3. Its kind in `surface.py` (`OF`), and for this game a rule in `assets/micro_surfaces.json` when a grain of its own is worth 1.4 MB.
4. `python3 tools/check_surfaces.py --sheets <folder>` and `tools/materials/swatches.sh out.jpg NAME`: look at it.

## The check, the same for both games

`check_surfaces.py --sheets <folder>` (materials) fails on: soft clouds instead of marks of 2 to 8 and 8 to 40 mm; the same scan as
another material, however coloured, turned or mirrored; one mark that stands out at every repeat; too dark or too bright; no row in the list;
and for metal: no smooth part, one gloss all over, grain in the colour (reads as sand or cork), or hand-sized
patches in the colour and shine (camouflage on a big door), dents all over (crumpled foil). It also fails on a pattern of another family:
streaks both ways in clay, stone, leather or plastic read as cloth, strong streaks one way in clay or stone as wood.
`check_surfaces.py <models>` fails on: plain, blurred or missing pictures; parts with no texture placement; pictures pulled out of shape;
round flat faces whose marks run to the middle (sunburst); clay-like carving; the same ornament stamped three times. A slot called `KD_<name>` finds its sheet in `textures/` beside the models.
`swatch.py` prints whether a metal still shines on the finished test plate: brightest to darkest at least 4.4 to 1 (the metals that
looked like cork had 2.0 to 4.35).

## Every placed copy differs

A random number per placed copy moves the shade, the gloss, where metal is dull, and which stretch of the sheet is used. In Unreal this is
`PerInstanceRandom` (input `Copy` of the grain node). Things laid side by side without a gap (walls, floors, plaster) keep their
sheet running on, or seams would show: they differ by shade, stains and streaks only. Shapes are the same in every copy, so carved
ornament needs several variants, and single actors that are not instanced get no number of their own yet.

## Lessons

- Metal is recognised by its shine. Marks belong in the gloss, very little in the colour. Bright base colour (gold .95 .75 .37), dull patches
  next to smooth ones, grain only in the dull ones. Equal grain everywhere is cork.
- Tarnish on the sheet stays close to the bare colour; strong darkening comes from the place (corners, hollows). Look at a new metal on
  something huge too: the bank door, 27 m, showed camouflage that the test plate had hidden.
- Never brighten metal over 1: gold and copper turn white and grey at the edges.
- Shiny things need something to mirror: a flat grey sky makes the best brass look like cardboard. `surface.mirror()` gives pictures a sky, a
  horizon and dark ground that only mirrored rays see. In Unreal, Lumen and the sky do that.
- Rust sits in corners, under fittings, in runs. Never as even blotches.
- Woven cloth looks alike to a computer because threads are regular; the look-alike check flattens those peaks first.
- A scan's name lies. Look at it before use.
- Round ends and lids need the sheet laid flat; laid round, all marks meet in the middle like a sunburst (`kd.lathe` does this).
- Pots: grit, burnt specks and pits of a real fired tile (`forge.pottery` joins pieces from the middle of tiles, 8K scans); turning rings are
  faint and broad. Deep or fine rings look like boards, a clay scan with streaks looks like cloth.
- Smooth things stay smooth: pots, suede, sail canvas and paper have the lower limit. Forced up to the full limit they turned blotchy or into
  felt. If a material only passes by getting blotchy, the limit is wrong for it.
- Big ironwork is dark, oily and flat; hammer dents only on armour and kettles. Look at a new metal in a whole scene, not only on the plate.
- Cloth sheets are undyed; dye comes from the stain on the piece, and the bright rim of velvet takes the dyed colour.
- Velvet and other pile: fine quiet marks and light caught at the rim. Strong grain makes it carpet.

## Proof (2026-12-30)

`tools/materials/proof.py`: a chest, a telescope, pots, a pump, an upholstered bench and a fountain, shapes and material names only.
Four were right the first time. The bench's velvet looked like carpet and the telescope's round brass ends had a sunburst; both causes
are now rules above. Pictures: project files `materials/pictures/`.
