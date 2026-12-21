# GV — Gun and vehicle variants from part kits (Neon pass 1)
Read `/work/neon3/_common/COMMON.md` first. Job folder: `/work/neon3/GV` (write only here).

Goal: many visual + stat variants of guns and vehicles assembled from part kits by rules (like Borderlands-lite but
grounded). What exists: guns (`data/defs/Things/Weapons.json`, `WeaponsMore.json`, `WeaponParts.json`,
`docs/design/weapons.md`, `weapon-quality.md`, `creator-weapons.md`), vehicles (`docs/design/vehicles.md`,
`data/defs/Things/Aircraft.json`, `BuildingsTransport.json`, Batch21 vehicles), gun models list in `assets/*.json`.
Keep every existing gun/vehicle exactly as it is: variants are added as children of them.
- Part slots per gun family: receiver, barrel (length/profile), muzzle device, stock, grip, handguard, magazine type
  (and size), sight/optic, rail accessories (light, laser, foregrip), finish (paint, wear, rust, wood/polymer). Each
  part: attach points (sockets), compatible families, stat modifiers (small, RimWorld quality-style: accuracy,
  range, cooldown, mass, value), rarity by tech level and faction.
- Vehicle part slots: chassis, body panels, wheels/tracks, armour plates, roof rack/cargo, weapon mount, lights,
  bull bars, paint/livery/faction marks, damage states.
- Rules: compatibility + clearance (no part intersections: use socket boxes), faction/era styles, seeded variant
  names (our naming rules), trader and raider loadouts pick variants by wealth.
- Sim output: variant defs generated at load (parent + parts + stat mods) and a visual parts list the Unreal side
  attaches to sockets. Part meshes: list what the existing models already provide, and NEW_PIECES.md for parts that
  must be modelled (one brief line each, kit-scale and socket positions).
- Textures: gun finishes and vehicle paint/wear as scan-based materials + decal rules (scratches, mud, rust, decals).
- Code: `colony::partkits`, prefix `partKit`. Tests: every variant valid (no missing sockets, no overlaps, stats in
  bounds), same seed same variant, variety spread per family.
