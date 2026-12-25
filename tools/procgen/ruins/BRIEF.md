# RW — Ruins and wrecks (Neon pass 1)
Read `/work/neon3/_common/COMMON.md` first. Job folder: `/work/neon3/RW` (write only here).

Goal: believable ruins and wrecks on maps by rules. What exists: `game/Plugins/ColonySim/Source/ColonySim/Private/
MapFeatures.cpp` (simple ruin walls, 68% standing), wall kits / wall holes / breakage (`docs/design/wall-kits.md`,
`wall-holes.md`, `breakage.md`, `destruction.md`), mech wrecks (`docs/design/mech-warfare.md`), ship parts
(`data/defs/Things/ShipParts.json`), aircraft/vehicles (`docs/design/vehicles.md`, `aircraft.md`), crash landing.
Keep MapFeatures' current output as one style; add more.
- Ruin types: collapsed colony houses, pre-war concrete bunkers, overgrown temple/stone ruins, industrial yards,
  derelict outposts, crashed shuttles / dropships / spaceship hull sections (trench + debris field along the
  approach angle), burnt-out vehicles, downed mechs half buried, battlefield leftovers (craters, barricades).
- Rules: era + material + decay age -> which walls stand (load paths: walls fall from the top and away from damage,
  corners last), rubble piles at the foot of fallen walls, roof collapse, floor tiles broken, rebar, overgrowth by
  age (moss, vines, trees through floors, using the forest layer idea), soot from old fires, sand/mud drifts on the
  wind side, puddles inside. Loot and danger rooms keep using existing LootTables/MapFeatures hooks.
- Sim output: real walls/floors/things (with HP from RimWorld) where they are buildable, plus cosmetic debris pieces
  in terrain_props.json format. Wreck pieces reuse existing models by name (vehicles, mechs, ship parts) with a
  damaged/burnt material flag; list new wreck pieces needed in NEW_PIECES.md.
- Textures: weathered concrete, broken plaster, rusted metal, scorched paint, mossy stone, cracked tiles: many scans.
- Code: `colony::ruins`, prefix `ruinGen`. Placement never on water/roads/steep cliffs; flat enough per footprint.
