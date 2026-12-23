# The factions' towns: clans, raiders, the Concord

sneed, 2026-12-23: towns "of different levels adhering to faction and aesthetics", by universal rules. One planner and one look
rule serve every faction; what differs is data. A new faction's towns are a new entry in `data/defs/Rules/TownStyles.json`,
its wall and yard things, and its pieces.

| Style | Factions | What it looks like |
|---|---|---|
| `ClanGentle` | gentle clans | open village: mat, cane and mud huts, steep thatch, a fire ground, gardens; no wall, no guns |
| `ClanFierce` | fierce clans | the same people behind a palisade with a totem gate, banners and watch towers |
| `ClanSavage` | savage clans | palisade, skulls and trophies |
| `Pirate` | raiders | freight containers, sheet iron and planks along a crooked track, burn barrels, wrecks, a scrap wall with guns |
| `Concord` | the imperial towns | white plate, dark glass and gold along an avenue, a command tower, banners, lit walls and guns |

The Concord is a spacer empire: no crowns, thrones or medieval signs. Its sign is the four-pointed star in a ring.

## The parts

1. **Plan** (`TownGen.h`, `planTown(defs, style, tier, seed)`): picks sizes for the tier (three each), lays square, lanes, gate, town
   wall, houses, fields, things and guns. The result is the same JSON as a hand-made `TownLayouts` def, so
   [the town brain](town-ai.md) runs it like any other town. `townPlanSound` says whether everything is reachable, nothing overlaps
   and every kind of building the style must have is there; the planner tries up to eight seeds until it is.
2. **On the map** (`Sim::stampTown`): the ground inside is cleared and levelled, houses are built from the style's own walls (`TW_*`,
   `data/defs/Things/FactionTowns.json`), people move in. Guns belong to the town and only fire while it is hostile.
3. **The look** (`TownDress.h`, `dressTown(sim, town)`): faces on the walls, corners, doors, roofs (hip, gable, shed or flat with a
   parapet), what hangs on walls and stands at their feet, the town wall and its gate. It is worked out from what stands *now*:
   a wall that falls takes its face with it. Nothing of it is saved and nothing in the sim reads it.
4. **Drawn** by `USiteDressSubsystem`, like the places to explore: one instanced mesh a kind, roofs hidden with the game's roofs.

On the world, a settlement of a faction with a style gets its planned town when a caravan walks in; the tier comes from the
settlement. Others keep the old base. `Sim::townPlanOf(settlement)` gives the plan without a map.

## Pieces

133 models, made by `tools/towns/` (`clan.py`, `pirate.py`, `concord.py`, `yard.py` on the kit in `kit.py`), 26 shared sheets from Poly
Haven scans (`sheets.py`). Names: `TR_` clan, `PR_` raider, `CR_` Concord, `TW_` things with a def. All are one metre wide.

- A wall piece has the wall's outer face at y = 0 and its front to -Y. Corner and town wall pieces stand on the cell's middle.
- A roof piece has its lower outer edge at the origin and rises to +Y. Suffixes: `_Slope`, `_Eave`, `_Hip`, `_EaveHip`, `_Verge_L/R`,
  `_EaveVerge_L/R`, `_Tri_L/R` and `_Fill` (the gable's wall), `_Ridge`, `_Finial`, `_Top`, `_Flat`, `_Parapet`, `_ParapetCorner`.
- Slots ending in `_Glow` shine.

## Make and check

```
python3 tools/towns/sheets.py <sheets> <scans>          # 26 sheets
python3 tools/towns/kit.py <out> <sheets> [prefix...]   # GLBs, about 15 s for all
python3 tools/towns/list_art.py <out>                   # assets/codex_art.json
python3 tools/towns/solids.py <out>                     # data/defs/Solids/Solids.json for the TW_ things
./build/townplan all 1 --count 60                       # soundness of 60 towns of every style and tier
./build/townplan Pirate 5 --tier 1 --json > t.json      # one plan with its look
python3 tools/towns/preview.py t.json t.jpg --kit <out> --sheets <sheets> --scans <polyhaven> --eye 30 -6 1.8 --look 33 30 3
```

Tests: `Tests/TownGenTests.cpp`. In the game: title, Debug, "Clan village", "Pirate den", "Concord garrison town".

## Not yet

- Never compiled or seen in Unreal. Look at first: which way roofs and corners turn, and the frame time with a whole town in view.
- House insides are the town brain's stand-in rooms (beds, benches, stores), without decoration of their own.
- Houses have one floor; the Concord's command tower is a shape on the roof.
