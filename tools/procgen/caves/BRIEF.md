# CV — Caves and mines (Neon pass 1)
Read `/work/neon3/_common/COMMON.md` first. Job folder: `/work/neon3/CV` (write only here).

Goal: natural caves inside mountain ranges and abandoned/working mines, by rules. What exists: mountains + overhead
rock (`docs/design/mountains.md`, `mapgen.md`, `mining.md`, `deep-mining.md`, `roofs.md`), mineables
(`data/defs/Things/Rocks.json`, `Private/Mineables.cpp`), rock kit pieces (`assets/rock_kit.json`), terrain dress.
- Natural caves: RimWorld-style cave tunnels under thick mountain roof (branching worm tunnels with chambers, widths
  and branch odds from RimWorld's GenStep_Caves numbers), plus tropical karst: sinkholes/cenotes with water,
  river caves, sea caves at cliffs, collapsed entrances, skylights where the roof is thin (light shafts).
- Cave dressing: stalactites/stalagmites/flowstone, wet walls, pools, guano, rubble, crystal/ore glints on mineable
  veins, cave insects' hive spots (existing Hives defs), bats not modelled (no living things).
- Mines: abandoned mine adits into cliffs (timber sets every ~1.5 m, rails, carts, lamps, collapsed sections,
  ore spoil heaps outside, headframe for shafts), quarry pits with benches. Player mining later reuses the rules.
- Lighting rules for the Unreal side: darkness, which pieces emit light, fog volumes.
- Sim output: rock cells cleared / roofed as caves (real map change), plus cosmetic dressing pieces (terrain_props
  format) and texture layers (cave floor mud, wet limestone, flowstone, basalt, guano, mine timber, rusty rails).
- Code: `colony::caves`, prefix `caveGen`. Caves never break the existing river/waterfall rules; entrances reachable.
