# Ground markers

World of Warcraft style glowing circles on the ground (sneed 2026-12-08: "more detail, finer lines, greenish; this circle
pattern will be used for a lot of things"). First use: the K heroic leap's target.

## Look

Two layers, each a grey mask texture (1024 px, uncompressed, with mips so fine lines stay clean far off), projected
straight down as translucent decals so the circle lies over slopes, rocks and floors:

- **Rim** (still): a bright main ring with a soft glow, a thin ring either side, 96 fine tick marks (every 8th longer),
  four chevrons pointing in at the diagonals, and a faint fill that brightens towards the edge.
- **Runes** (turning slowly, 14 degrees a second): a band of 36 rune glyphs and 4 diamonds between two thin rings, an
  eight-pointed figure (two squares) in a ring, a dashed inner ring and a small ring with a soft dot in the middle.

The pictures are drawn from shapes in `game/Source/Rim3DEditor/GroundMarkerPattern.h` (plain C++, so a tool can draw them
for a look without Unreal). The fight-materials art step (FightMaterials commandlet) makes
`/Game/Rim3D/Generated/Markers/T_GroundMarkerRim1`, `T_GroundMarkerRunes1` and the decal material `M_GroundMarker1`
(parameters Mask, Color, Opacity, Glow; the glow is steady under any exposure). To change a picture, edit the pattern and
bump `GroundMarkerPattern::kVersion` and the paths in `GroundMarkerSubsystem.cpp`.

## Use

`UGroundMarkerSubsystem::Draw(Key, Centre, RadiusCm, Style)` every frame it should show (immediate mode, like
DrawDebugCircle); one not drawn for a frame goes away. A new one grows in over 0.12 s and its glow breathes gently.
Styles: **Target** (WoW green, the heroic leap), **Friendly** (blue), **Danger** (red). Without the art it draws thin
debug circles in the same colour.
