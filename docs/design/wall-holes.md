# Wall holes (realistic chunks and holes in walls)

sneed 2026-12-14: walls should take real damage like a destroyed city block: chunks knocked out where hits land,
jagged holes, brick/rebar inside, hanging pieces that fall when nothing holds them, rubble and dust. One automatic
rule for every wall (new walls included, no hand work). Repair works by HP as before and puts the pieces back
in reverse order.

## Sim (decides)

- `Holes.h`: `BuildingHoles` logs each hit on a building (`x,y,z` in metres, HP before, damage taken, kind
  Shot/Blow/Blast). Logged by `CombatSystem::damageStruck` (shots, melee) and `explode` (blasts). At most 40 hits;
  the two oldest merge.
- A hit shows `clamp(hpBefore - hpNow, 0, damage)`, so as repair raises HP the newest hits mend first (reverse
  order). `Holes::trim` drops mended hits and removes the log at full HP. Saved (section `holes`).
- Snapshot: `Snapshot::holes` + `ThingView::firstHole/holeCount`.
- `WallFracture.h/.cpp` (plain C++, deterministic, tested): builds a fracture kit for a wall's boxes once per
  wall + material: Masonry (bricks in running bond, two wythes), Concrete (jagged Voronoi lumps + two rebar mats),
  Frame (planks, skins and studs), Sheet (plates + studs). `carve(kit, hits, maxHp)` removes pieces near each hit
  until the lost volume matches the damage (`0.85 L^1.5`, blows dig deeper than blasts), then finds pieces no
  longer connected to the ground or wall ends: those fall. `barRuns` gives rebar that snaps or bends where its
  concrete is gone.

## Unreal (shows)

- `UWallHoleSubsystem` (cvars `Holes.*`): for each built link wall with holes, the Fixed wall instance is hidden and
  the kit is drawn as a procedural mesh (outer faces with the wall's own stuff material, cut faces with #621's inside
  materials, rebar rusty iron). Kits build on a worker thread.
- Pieces knocked out fly as chunks out of the struck face (or out the back for blasts); fallen islands break into
  lumps. Chunks run on a light integrator, bounce, settle on the ground or on rubble and freeze. Budget
  `Holes.MaxChunks` (500), full detail within `Holes.FullRange`, chunks within `Holes.ChunkRange`.
- Dust and debris trails via `UBlastFxSubsystem`, tinted by the stuff colour; landing dust.
- Repair: pieces come back as HP rises (mended hits drop off). A fully destroyed wall still goes to the wreck path
  (`destruction.md`, `breakage.md`).
- Smoke `holes`: granite, wood, steel and concrete walls; shots, blast (4 frames), close-ups, behind, repair.

## Not yet

Windows, doors and ceilings/floors don't hole (ceilings are terrain without HP). Non-wall buildings use #621.
