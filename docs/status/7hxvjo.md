# Floating rocks and mountains (7hxvjo, 2026-12-23)

sneed asked for floating rocks and mountains over the tropics. Design: `docs/design/sky-rocks.md`. On top of
`mks6fz-empire`; no PR until the PC line is clear.

- **Sim:** `SkyRocks` (made with the map), `SkyMesh`, `SkyDress`; new walkable level `Map::kSkyLevel` = 4
  (`kAllLevels` = 5, `kLevels` still 4 for the storeys); cover, shots, craft, parkour, mining, orders and saves know it.
  New ore `Ore_Loftiron` and item `Loftiron`. **A saved jungle map gains its
  rocks when loaded** (maps are made again from their seed), without the ore.
- **Unreal:** `SkyRocksSubsystem`, falls in `WaterfallSubsystem`, picking and cut rules for level 4. uecheck passes, **never
  compiled**. No new art steps; needs cliff-scans-*, plant-art, water-art and terrain-look as they are.
- **Harpies (x9nzvn)** use `Map::skyRocks().nests()`, `topAt`, `solidAt`, `lumps()`: don't rename these.
- **PC test:** smokes `skyrocks mountains`. First look at: local fog banks (density is a guess), root bark standing still,
  scans' front side, frame rate under the main rock.
- **Not done:** building on tops, felling trees there, a use for loftiron.
