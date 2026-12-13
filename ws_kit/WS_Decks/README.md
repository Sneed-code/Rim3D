# WS_Decks · Vehicle workshop

A modular workshop deck and roof kit for the supplied 20 × 16 m cell layout. Open **WS_Decks.glb** to inspect the assembled kit. It contains the intact deck run only, with shared meshes, 24 lamp sockets and 142 rail segments. The grey context models in the shop renders represent the other two runs. Import individual files in **pieces/** for destructible gameplay.

## Measurements and pivots

Metres in Blender. X runs west to east, +Z is up and the front faces −Y. The default glTF exporter writes Y up, so a Blender position (x, y, z) becomes (x, z, −y). Positions, axes and bounds in **pieces.json** and **rig.json** are in Blender coordinates. The assembled mesh envelope is 20.142 × 16.142 × 10.1 m including the perimeter feet. The assembly contains 2,584,720 placed triangles, including marker shims.

| Piece | X × Y × Z (m) | Intact tris | Chunks | Broken tris | Placed |
|---|---|---:|---:|---:|---:|
| WS_F_DeckGrate | 1 × 1 × 0.301 | 6344 | 4 | 6992 | 92 |
| WS_F_DeckPlate | 1 × 1 × 0.3032 | 5168 | 4 | 5392 | 12 |
| WS_F_Roof | 1 × 1 × 0.324 | 4460 | 4 | 5024 | 248 |
| WS_F_RoofLamp | 1 × 1 × 1.304 | 6614 | 5 | 7178 | 24 |
| WS_F_Skylight | 1 × 1 × 0.3519 | 2820 | 7 | 2864 | 48 |
| WS_F_WallBase | 0.01 × 0.01 × 0.01 | 28 | 0 | 0 | 176 |
| WS_P_Crane | 11.615 × 11 × 3.1999 | 45352 | 11 | 45700 | 1 |
| WS_Rail | 1 × 0.142 × 1.1 | 3180 | 6 | 3324 | 142 |
| WS_Stairs | 1 × 3 × 4 | 18520 | 5 | 19256 | 2 |

Each intact root has its pivot at the cell centre at floor level. WS_Rail uses the middle of a 1 m edge. The rail post sits just inside the leading end. WS_Stairs climbs from +Y to −Y over 15 rises of 200 mm. Its handrails extend to 4 m above its bottom datum. The two flights follow layout.json and the kit brief where the drawing differs. Deck joists reach −0.30 m.

**WS_P_Crane** is the fixed runway. **WS_P_Crane_Bridge** is its moving sibling, pivot (0.6, 0, 1.7), translating along +Y. The trolley, drum, pendant and suspended load block travel with it. Mechanical travel limits in rig.json are measured relative to the parked position. They allow room for the end stops. The moving envelope can intersect pendant cables at other parking positions. Check in-game lamp clearance before enabling unrestricted motion. The rig defines transforms and sockets only. It contains no animation clip or physics controller.

**WS_F_RoofLamp** has a **LIGHT** socket at (0, 0, −1.269). Use a downward 3200 K light. The LED surface is emissive. The preview renderer adds area lights at the sockets. WallBase is a 10 mm hidden marker. Its broken view repeats the unbreakable marker from another angle.

## Destruction

Load either the intact objects or the numbered **__Cnn** objects. Both are present at rest in each standalone GLB so a viewer that displays every node at once can show coincident surfaces. Hide the chunks initially, then hide the intact meshes and enable the chunks on fracture. Their local origins are at their own volume centroids. The first six crane chunks are fixed runway sections. Apply bridge motion to the remaining crane chunks before detaching them. Inside surfaces use **WS_D_Inside**, with a blue fracture strip for the five glass shards.

Each mesh contains closed subcomponents. The exterior and fracture transforms are checked against the exported triangle data. The mass calculation uses 7,850 kg/m³ for steel components and 2,500 kg/m³ for glass. Game masses approximate hardware as its main material. Touching or welded fasteners, terminals and other intersecting subcomponents are not Boolean-unioned. Masses sum component volumes and are not engineering load estimates. Hollow girder plates, sheet skins, foil returns, glazing curbs and the pressed reflector use modelled wall thickness. Some slender rods, tubes and fittings use solid stock. Damage bends on the grate are present in both states so the fragments reconstruct the original surface.

## Surfaces

Original procedural PNG maps, generated locally. BaseColor and Emissive use sRGB. Normal uses OpenGL +Y. Read ORM as linear red occlusion, green roughness and blue metallic. Set UV0 to repeat. The game kit uses tiling and overlapping trim strips, with per-instance UV phase variants in the assembly. Use similar offsets in the game to break up repetition. No lightmap UVs or baked lighting are included.

| Material | Use |
|---|---|
| WS_D_Steel | Dark structural steel, zinc, rubber, copper and foil trim bands |
| WS_D_Amber | Chipped industrial enamel and diagonal hazard panels |
| WS_D_Plate | Checker relief and oil spots |
| WS_D_Roof | Rain stains, oxidation, dust and droppings |
| WS_D_Glass | Tinted reflective pane, water marks and leaf litter |
| WS_D_Lamp | Warm LED diffuser |
| WS_D_Inside | Torn metal and glass cut edges |
| WS_D_Concrete | Sealed workshop slab, 4 × 4 m repeat, control joints on tile boundaries |
| WS_D_ConcreteStain | Separate oil decal, straight alpha on both 2048 maps |

All other maps are 4096 × 4096. The concrete set and decal are loose ground materials. The piece files embed their own maps. The rubber mat was optional and was omitted to keep the embossed walking surface visible.

<details><summary>Texture files</summary>

- `textures/T_WS_D_Amber_BaseColor.png`
- `textures/T_WS_D_Amber_Normal.png`
- `textures/T_WS_D_Amber_ORM.png`
- `textures/T_WS_D_Concrete_BaseColor.png`
- `textures/T_WS_D_Concrete_Normal.png`
- `textures/T_WS_D_Concrete_ORM.png`
- `textures/T_WS_D_ConcreteStain_BaseColor.png`
- `textures/T_WS_D_ConcreteStain_ORM.png`
- `textures/T_WS_D_Glass_BaseColor.png`
- `textures/T_WS_D_Glass_Normal.png`
- `textures/T_WS_D_Glass_ORM.png`
- `textures/T_WS_D_Inside_BaseColor.png`
- `textures/T_WS_D_Inside_Normal.png`
- `textures/T_WS_D_Inside_ORM.png`
- `textures/T_WS_D_Lamp_BaseColor.png`
- `textures/T_WS_D_Lamp_Emissive.png`
- `textures/T_WS_D_Lamp_Normal.png`
- `textures/T_WS_D_Lamp_ORM.png`
- `textures/T_WS_D_Plate_BaseColor.png`
- `textures/T_WS_D_Plate_Normal.png`
- `textures/T_WS_D_Plate_ORM.png`
- `textures/T_WS_D_Roof_BaseColor.png`
- `textures/T_WS_D_Roof_Normal.png`
- `textures/T_WS_D_Roof_ORM.png`
- `textures/T_WS_D_Steel_BaseColor.png`
- `textures/T_WS_D_Steel_Normal.png`
- `textures/T_WS_D_Steel_ORM.png`

</details>

## Review and validation

The initial 32 CPU proofs showed weak web detail, straight broken bar ends, washed-out guardrails and lift placeholders hiding the stair entrance. The revision added splice plates and hex fasteners, bent sections at the grate break, nosing wear strips and rail joint detail. It adjusted the studio exposure and interior camera position, thinned the curb and lamp walls, restored the rail edge envelope and increased UV density on bevels. The lowest measured area-based UV density was 1,131 px/m. A final close-up reframes the hook below the drum. The final renders use Blender 5.3.1 CPU Cycles with 64 adaptive samples and denoising at 1600 × 1200.

The binary checks test embedded PNG bytes, ORM binding, names, dimensions, origins, triangle ceilings, UV areas, closed edge winding, volume and correspondence of exterior triangle centroids after reassembly. See **validation.json**. Runtime collision, destruction simulation and Unreal import have not been tested. Material repetition may still be visible on large arrays of identical loose tiles.

## Rebuild

Run from this folder using Python 3.13 with NumPy, Pillow, SciPy and OpenCV. The launcher runs the installed Blender 5.3.1 in the background with local preferences, CPU rendering, redirected logs and no helper windows.

1. `python scripts/run.py version texture model check`
2. `python scripts/run.py render:proof assemble:proof:all` for reduced-size review copies under tmp/proofs.
3. `python scripts/run.py render assemble:export:all extras:all check:final deliver`

The build scripts read the supplied layout.json and use the supplied brief, concept and drawings as design references. No downloaded texture or mesh assets are used.
