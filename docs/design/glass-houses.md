# Glass houses

sneed, 2026-12-14 (with a concept picture of a steel-framed greenhouse): "a photorealistic glass house with breakable
windows. A structure you can build yourself, with curved dome and arch options, customizable wall heights and higher
levels. It protects plants from outside things including fire and blight and increases growth rates. Sounds, physics,
repair, glass house doors. Glass is a manufactured material made from stone chunks. Irrigation is a separate loose thing
set up outside like a cooler and connected to it, and it waters the plants. Realism is key, destruction physics too. Glass
is thin, 3 cm. And construction phases."

Code: `ColonySim/GlassHouses.h`, `Private/GlassHouses.cpp`; phases in `Construction` (`frameShare`, `workCap`,
`canWork`); glazed walls in `Windows` (`building.glazed`). Unreal: `GlassHouseSubsystem` (walls, roofs, hoses, shards),
the roof shape button in `OrdersSubsystem`. Data: `Things/GlassHouses.json` (Glass, GlassWall, GlassDoor,
GlassDoubleDoor, Irrigator), `Recipes/Smelting.json` (MakeGlass), `Rules.json` (`GlassHouseRules`), 30 sound cues in
`SoundCues/Cues.json`, pre-made `data/blueprints/GlassHouse.json` and `GlassHouseLarge.json`
(`tools/glasshouse/make_blueprint.py`). Tests: `Tests/GlassHouseTests.cpp`. Art and sounds: Codex Astra 6.3 high, briefs in
`tools/glasshouse/`. RimWorld has no glass houses: every number here is ours.

## Glass

`Glass` is an item made at the electric smelter from **one stone chunk of any kind** (granite, limestone, sandstone,
slate, marble) → **10 glass**, 1440 work (the smelter's usual bill). Mass 0.5, value 2.2 (a little over steel).

## Pieces

| Def | What | Cost | HP | Work |
|---|---|---|---|---|
| GlassWall | a glass house wall cell: steel kick panel to 60 cm, then 3 cm glass in a 5 cm steel frame | 5 steel, 15 glass | 220 | 360 |
| GlassDoor | a swinging glass door | 30 steel, 10 glass | | as a door |
| GlassDoubleDoor | two cells, sliding leaves, opens 1.5 x as fast | 60 steel, 20 glass | | |
| Irrigator | 2 x 1 loose pump unit, 150 W | 75 steel, 2 components | | |

Glass walls drag like walls (`dragShape Outline`), build over other walls' places, and stack up to three storeys like any
wall (keys 1/2/3, tall-walls). Upper storeys are glass from 10 cm up (`glazed.upperSillDm`).

## What makes a glass house

Every 30 steps (or when buildings or roofs change) the sim finds enclosed ground-level rooms whose wall ring is at least
**half** glass walls and glass doors (`glazedShare` 0.5). Such a room is a glass house. Its roof is the room's roof
(Rooms roofs an enclosed room by itself). It is **sealed** when every pane is whole and the roof is complete.

Inside a sealed house:
- **Plants grow 1.2 x as fast** (`growthFactor`), and **1.25 x again (1.5 x)** when an irrigation unit waters it.
  A breached house (broken pane or open roof) gives only 1.05 x.
- **Blight** can't reach the plants (`DisasterSystem::blightPlant` refuses sheltered cells).
- **Fire** doesn't spread in from outside (`Fire::spreadFrom` skips a sheltered cell from an unsheltered one). Fire that
  starts inside still burns.
- **Light**: the floor gets 90 % of the daylight (`skyShare`) though roofed, so plants grow as outdoors.
- Weather (rain, snow, cold) is kept out like any roofed room.

## Irrigation

An `Irrigator` is set up **outside**, like a cooler: within 8 cells (`building.irrigator.reachCells`) of a glass wall of
the house. While it has power and runs, it connects by a hose to the nearest glass wall (ties: the lower house id) and
waters up to 160 floor cells (`cells`). A house whose every floor cell is watered gets the irrigated growth. Several
units add up for a big house. The hose is drawn on the ground from the pump's outlet to the wall's kick panel.

## Breaking and repair

A glass wall's pane breaks like a window (`Windows`, `Combat::breakWindow`): bullets, blows and blasts. The break takes
**20 % of the wall's hit points** (`brokenPaneDamage`), so the wall is damaged and builders come to **repair** it (auto
repair, R). When a glass wall with a broken pane is back at full hit points the glass is fitted again
(`reglazeMended`, a `WindowChanged "glazed"` event). Glass houses can't have windows cut into them or filled in.

On screen a broken pane throws **22 glass shards with physics** from where it was hit, away from the shooter: five big
plates that drop near the wall and small pieces that fly. They settle, lie 18 to 30 s and shrink away (cap 220,
`GlassHouses.ShardCap`). Toothed remains stay in the frame until it is reglazed. The wall's `break` sound
(`Glass_BulletBreak`) plays at once and `Shards_Small` as they land.

## Building it (phases)

`building.phases` on a def: `frameShare` 0.55 and the glazing materials (`Glass`). A builder can work a frame as soon as
the **non-glazing materials** (steel) are in, but only up to 55 % of the work: the steel frame goes up. Once the glass is
delivered the rest of the work fits the panes. On screen: the post rises, the kick panel and rails appear, then the glass
goes in from the bottom. Doors work the same way (60 %).

## Roof shapes

Select a finished glass wall or door and click **Roof shape** to cycle **gable** → **arch** → **dome** (a
`ThingMarkCommand`, `GlassRoofGable/Arch/Dome`, saved in the `roofs` section, `glassStyles`). The roof spans wall centre
to wall centre over the wall tops:
- gable: 30° pitch, ridge along the longer side;
- arch: a segmental barrel vault, rise 0.4 x the span;
- dome: a superellipse dome (fills the corners), rise 0.5 x the shorter side;
- every rise is capped at 6 m.

Drawn as glass on steel ribs every metre (both ways on a dome), a heavier ridge beam, glass gable or arch ends with
uprights every metre. While the room's roof isn't finished only the ribs show. Roofs hide with `\` and with the level
cut-away like pitched roofs.

## Drawing (Unreal)

`UGlassHouseSubsystem` draws glass walls itself (`visual.drawnBy "glassHouse"`, BuildingSubsystem skips them): from each
cell's middle a half-cell toward every wall or door it joins. One procedural mesh per level with collision (frame, glass,
plan ghosts), one per roof, one for hoses. Glass uses `M_WindowGlass`, the frame the vertex-colour solid material.
Doors and the irrigator are drawn by BuildingSubsystem (box parts, Codex models once imported). Console:
`GlassHouses.Enable`, `GlassHouses.Shards`, `GlassHouses.ShardCap`.

## Art (Codex Astra 6.3 high)

Three runs, briefs in `tools/glasshouse/` (`make_briefs.py`), run on sneed's PC by `run_astra.ps1` into
`Rim3D_Codex\_glass\<Run>\`: `GH_Frame` (bars, posts, nodes, bases, doors, roof vent, gutters, glass textures),
`GH_Break` (shatter sets, remnants, 12 shards, irrigator, hoses and fittings) and `GH_Sounds` (about 35 cues). Cost: GH_Frame
42 min 124,108 tokens, GH_Break 36 min 124,663, GH_Sounds 14 min 69,972 (318,743 in all).

Imported now (`tools/glasshouse/make_entries.py`, GLBs copied to `Rim3D_Codex\GH_<Piece>\`): the **irrigation unit**
(`GH_Irrigator`, the Irrigator's `visual.mesh`) and the **12 shards** (`GH_Shard_01..12`, thrown by the subsystem with the
window glass material; thin boxes if missing). The frame bars, posts, nodes, doors, vents, gutters, shatter sets and hose
fittings are made and kept in `Rim3D_Codex\_glass\` for when the subsystem places real pieces (next step).
